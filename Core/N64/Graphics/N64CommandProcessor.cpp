/* Copyright (c) 2020 Themaister
 *
 * Permission is hereby granted, free of charge, to any person obtaining
 * a copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to
 * the following conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 * IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
 * CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
 * TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
 * SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#include "N64CommandProcessor.h"
#include "N64RdpTypes.h"
#include <chrono>

#ifdef __SSE2__
	#include <emmintrin.h>
#endif

#include "Shaders/N64Shaders.h"

using namespace Vulkan;

#define STATE_MASK(flag, cond, mask) do { \
    (flag) &= ~(mask); \
    if (cond) (flag) |= (mask); \
} while(0)

namespace N64Gpu
{
	N64CommandProcessor::N64CommandProcessor(Vulkan::Device& device_, void* rdram_ptr,
		size_t rdram_offset_, size_t rdram_size_, size_t hidden_rdram_size,
		CommandProcessorFlags flags_)
		: device(device_), rdram_offset(rdram_offset_), rdram_size(rdram_size_), flags(flags_), renderer(*this), timeline_worker(FenceExecutor { &device, &thread_timeline_value })
	{
		BufferCreateInfo info = {};
		info.size = rdram_size;
		info.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
		info.domain = BufferDomain::CachedCoherentHostPreferCached;
		info.misc = BUFFER_MISC_ZERO_INITIALIZE_BIT;

		if(const char* env = getenv("PARALLEL_RDP_DUMP_PATH")) {
			dump_writer.reset(new RDPDumpWriter);
			if(!dump_writer->init(env, uint32_t(rdram_size), uint32_t(hidden_rdram_size))) {
				LOGE("Failed to init RDP dump: %s.\n", env);
				dump_writer.reset();
			} else {
				LOGI("Dumping RDP commands to: %s.\n", env);
				flags |= COMMAND_PROCESSOR_FLAG_HOST_VISIBLE_HIDDEN_RDRAM_BIT;
			}
		}

		if(rdram_ptr) {
			bool allow_memory_host = true;
			if(const char* env = getenv("PARALLEL_RDP_ALLOW_EXTERNAL_HOST")) {
				allow_memory_host = strtol(env, nullptr, 0) > 0;
			}

			if(allow_memory_host && device.get_device_features().supports_external_memory_host) {
				size_t import_size = rdram_size + rdram_offset;
				size_t align = device.get_device_features().host_memory_properties.minImportedHostPointerAlignment;
				import_size = (import_size + align - 1) & ~(align - 1);
				info.size = import_size;
				rdram = device.create_imported_host_buffer(info, VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT, rdram_ptr);
				if(!rdram) {
					LOGE("Failed to allocate RDRAM with VK_EXT_external_memory_host.\n");
				}
			}

			if(!rdram) {
				LOGW("VK_EXT_external_memory_host not supported or failed, falling back to a slower path.\n");
				is_host_coherent = false;
				rdram_offset = 0;
				host_rdram = static_cast<uint8_t*>(rdram_ptr) + rdram_offset_;

				BufferCreateInfo device_rdram = {};
				device_rdram.size = rdram_size * 2; // Need twice the memory amount so we can also store a writemask.
				device_rdram.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT |
					VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
					VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;

				if(device.get_gpu_properties().deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) {
					device_rdram.domain = BufferDomain::CachedCoherentHostPreferCached;
				} else {
					device_rdram.domain = BufferDomain::Device;
				}

				device_rdram.misc = BUFFER_MISC_ZERO_INITIALIZE_BIT;
				rdram = device.create_buffer(device_rdram);
			}
		} else {
			rdram = device.create_buffer(info);
		}

		if(!rdram) {
			LOGE("Failed to allocate RDRAM.\n");
		}

		info.size = hidden_rdram_size;
		// Should be CachedHost, but seeing some insane bug on incoherent Arm systems for time being,
		// so just forcing coherent memory here for now. Not sure what is going on.
		info.domain = (flags & COMMAND_PROCESSOR_FLAG_HOST_VISIBLE_HIDDEN_RDRAM_BIT) != 0 ?
			BufferDomain::CachedCoherentHostPreferCoherent :
			BufferDomain::Device;
		info.misc = 0;
		hidden_rdram = device.create_buffer(info);

		info.size = 0x1000;
		info.domain = (flags & COMMAND_PROCESSOR_FLAG_HOST_VISIBLE_TMEM_BIT) != 0 ?
			BufferDomain::CachedCoherentHostPreferCoherent :
			BufferDomain::Device;
		tmem = device.create_buffer(info);

		ClearHiddenRdram();
		clear_tmem();
		InitRenderer();

		if(const char* env = getenv("PARALLEL_RDP_BENCH")) {
			measure_stall_time = strtol(env, nullptr, 0) > 0;
			if(measure_stall_time) {
				LOGI("Will measure stall timings.\n");
			}
		}

		if(const char* env = getenv("PARALLEL_RDP_SINGLE_THREADED_COMMAND")) {
			single_threaded_processing = strtol(env, nullptr, 0) > 0;
			if(single_threaded_processing) {
				LOGI("Will use single threaded command processing.\n");
			}
		}

		if(!single_threaded_processing) {
			ring.init(
				this,
				4 * 1024);
		}

		if(const char* env = getenv("PARALLEL_RDP_BENCH")) {
			timestamp = strtol(env, nullptr, 0) > 0;
		}
	}

	N64CommandProcessor::~N64CommandProcessor()
	{
		idle();
	}

	void N64CommandProcessor::begin_frame_context()
	{
		// scanout() already drained the ring and submitted all pending RDP work.
		device.next_frame_context();
	}

	void N64CommandProcessor::InitRenderer()
	{
		if(!rdram) {
			is_supported = false;
			return;
		}

		renderer.set_device(&device);
		renderer.SetRdram(rdram.get(), host_rdram, rdram_offset, rdram_size, is_host_coherent);
		renderer.SetHiddenRdram(hidden_rdram.get());
		renderer.SetTmem(tmem.get());

		unsigned factor = 1;
		if(flags & COMMAND_PROCESSOR_FLAG_UPSCALING_8X_BIT) {
			factor = 8;
		} else if(flags & COMMAND_PROCESSOR_FLAG_UPSCALING_4X_BIT) {
			factor = 4;
		} else if(flags & COMMAND_PROCESSOR_FLAG_UPSCALING_2X_BIT) {
			factor = 2;
		}

		if(factor != 1) {
			LOGI("Enabling upscaling: %ux.\n", factor);
		}

		RendererOptions opts;
		opts.upscaling_factor = factor;
		opts.super_sampled_readback = (flags & COMMAND_PROCESSOR_FLAG_SUPER_SAMPLED_READ_BACK_BIT) != 0;
		opts.super_sampled_readback_dither = (flags & COMMAND_PROCESSOR_FLAG_SUPER_SAMPLED_DITHER_BIT) != 0;

		is_supported = renderer.InitRenderer(opts);

		vi.set_device(&device);
		vi.SetRdram(rdram.get(), rdram_offset, rdram_size);
		vi.SetHiddenRdram(hidden_rdram.get());
		vi.set_renderer(&renderer);

		Vulkan::ResourceLayout layout;
		shader_bank.reset(new ShaderBank(device, layout, [&](const char* name, const char* define) -> int {
			if(strncmp(name, "vi_", 3) == 0) {
				return vi.ResolveShaderDefine(name, define);
			} else {
				return renderer.ResolveShaderDefine(name, define);
			}
		}));
		renderer.SetShaderBank(shader_bank.get());
		vi.SetShaderBank(shader_bank.get());
	}

	bool N64CommandProcessor::DeviceIsSupported() const
	{
		return is_supported;
	}

	void N64CommandProcessor::SetValidationInterface(ValidationInterface* iface)
	{
		renderer.SetValidationInterface(iface);
	}

	void N64CommandProcessor::ClearHiddenRdram()
	{
		clear_buffer(*hidden_rdram, 0x03030303);
	}

	void N64CommandProcessor::clear_tmem()
	{
		clear_buffer(*tmem, 0);
	}

	void N64CommandProcessor::clear_buffer(Vulkan::Buffer& buffer, uint32_t value)
	{
		if(!buffer.get_allocation().is_host_allocation()) {
			auto cmd = device.request_command_buffer();
			cmd->fill_buffer(buffer, value);
			Fence fence;
			device.submit(cmd, &fence);
			fence->wait();
		} else {
			auto* mapped = device.map_host_buffer(buffer, MEMORY_ACCESS_WRITE_BIT);
			memset(mapped, value & 0xff, buffer.get_create_info().size);
			device.unmap_host_buffer(buffer, MEMORY_ACCESS_WRITE_BIT);
		}
	}

	void N64CommandProcessor::HandleSyncFull(const uint32_t*)
	{
		renderer.FlushAndSignal();
	}

	void N64CommandProcessor::DecodeTriangleSetup(TriangleSetup& setup, const uint32_t* words) const
	{
		bool copy_cycle = (static_state.flags & RASTERIZATION_COPY_BIT) != 0;
		bool flip = (words[0] & 0x800000u) != 0;
		bool sign_dxhdy = (words[5] & 0x80000000u) != 0;
		bool do_offset = flip == sign_dxhdy;

		setup.flags |= flip ? TRIANGLE_SETUP_FLIP_BIT : 0;
		setup.flags |= do_offset ? TRIANGLE_SETUP_DO_OFFSET_BIT : 0;
		setup.flags |= copy_cycle ? TRIANGLE_SETUP_SKIP_XFRAC_BIT : 0;
		setup.flags |= quirks.u.options.native_texture_lod ? TRIANGLE_SETUP_NATIVE_LOD_BIT : 0;

		setup.tile = (words[0] >> 16) & 63;

		setup.yl = sext<14>(words[0]);
		setup.ym = sext<14>(words[1] >> 16);
		setup.yh = sext<14>(words[1]);

		// The lower bit is ignored, so shift here to obtain an extra bit of subpixel precision.
		// This is very useful for upscaling, since we can obtain 8x before we overflow instead of 4x.
		setup.xl = sext<28>(words[2]) >> 1;
		setup.xh = sext<28>(words[4]) >> 1;
		setup.xm = sext<28>(words[6]) >> 1;
		setup.dxldy = sext<28>(words[3] >> 2) >> 1;
		setup.dxhdy = sext<28>(words[5] >> 2) >> 1;
		setup.dxmdy = sext<28>(words[7] >> 2) >> 1;
	}

	static void decode_tex_setup(AttributeSetup& attr, const uint32_t* words)
	{
		attr.s = (words[0] & 0xffff0000u) | ((words[4] >> 16) & 0x0000ffffu);
		attr.t = ((words[0] << 16) & 0xffff0000u) | (words[4] & 0x0000ffffu);
		attr.w = (words[1] & 0xffff0000u) | ((words[5] >> 16) & 0x0000ffffu);

		attr.dsdx = (words[2] & 0xffff0000u) | ((words[6] >> 16) & 0x0000ffffu);
		attr.dtdx = ((words[2] << 16) & 0xffff0000u) | (words[6] & 0x0000ffffu);
		attr.dwdx = (words[3] & 0xffff0000u) | ((words[7] >> 16) & 0x0000ffffu);

		attr.dsde = (words[8] & 0xffff0000u) | ((words[12] >> 16) & 0x0000ffffu);
		attr.dtde = ((words[8] << 16) & 0xffff0000u) | (words[12] & 0x0000ffffu);
		attr.dwde = (words[9] & 0xffff0000u) | ((words[13] >> 16) & 0x0000ffffu);

		attr.dsdy = (words[10] & 0xffff0000u) | ((words[14] >> 16) & 0x0000ffffu);
		attr.dtdy = ((words[10] << 16) & 0xffff0000u) | (words[14] & 0x0000ffffu);
		attr.dwdy = (words[11] & 0xffff0000u) | ((words[15] >> 16) & 0x0000ffffu);
	}

	static void decode_rgba_setup(AttributeSetup& attr, const uint32_t* words)
	{
		attr.r = (words[0] & 0xffff0000u) | ((words[4] >> 16) & 0xffff);
		attr.g = (words[0] << 16) | (words[4] & 0xffff);
		attr.b = (words[1] & 0xffff0000u) | ((words[5] >> 16) & 0xffff);
		attr.a = (words[1] << 16) | (words[5] & 0xffff);

		attr.drdx = (words[2] & 0xffff0000u) | ((words[6] >> 16) & 0xffff);
		attr.dgdx = (words[2] << 16) | (words[6] & 0xffff);
		attr.dbdx = (words[3] & 0xffff0000u) | ((words[7] >> 16) & 0xffff);
		attr.dadx = (words[3] << 16) | (words[7] & 0xffff);

		attr.drde = (words[8] & 0xffff0000u) | ((words[12] >> 16) & 0xffff);
		attr.dgde = (words[8] << 16) | (words[12] & 0xffff);
		attr.dbde = (words[9] & 0xffff0000u) | ((words[13] >> 16) & 0xffff);
		attr.dade = (words[9] << 16) | (words[13] & 0xffff);

		attr.drdy = (words[10] & 0xffff0000u) | ((words[14] >> 16) & 0xffff);
		attr.dgdy = (words[10] << 16) | (words[14] & 0xffff);
		attr.dbdy = (words[11] & 0xffff0000u) | ((words[15] >> 16) & 0xffff);
		attr.dady = (words[11] << 16) | (words[15] & 0xffff);
	}

	static void decode_z_setup(AttributeSetup& attr, const uint32_t* words)
	{
		attr.z = words[0];
		attr.dzdx = words[1];
		attr.dzde = words[2];
		attr.dzdy = words[3];
	}

	void N64CommandProcessor::DrawTriangle(const uint32_t* words)
	{
		// The low opcode bits select a sequence of optional attribute blocks.
		// All eight variants start with the same four pairs of edge coefficients.
		uint32_t features = (words[0] >> 24) & 7;
		TriangleSetup setup {};
		DecodeTriangleSetup(setup, words);
		if(!features) {
			renderer.DrawFlatPrimitive(setup);
			return;
		}

		AttributeSetup attributes {};
		const uint32_t* next = words + 8;
		if(features & 4) {
			decode_rgba_setup(attributes, next);
			next += 16;
		}
		if(features & 2) {
			decode_tex_setup(attributes, next);
			next += 16;
		}
		if(features & 1) {
			decode_z_setup(attributes, next);
		}
		renderer.DrawShadedPrimitive(setup, attributes);
	}

	void N64CommandProcessor::HandleSetColorImage(const uint32_t* words)
	{
		constexpr FBFormat formats[] = { FBFormat::I4, FBFormat::I8, FBFormat::RGBA5551, FBFormat::RGBA8888 };
		uint32_t size = (words[0] >> 19) & 3;
		uint32_t format = (words[0] >> 21) & 7;
		FBFormat target = size == 2 && format != 0 ? FBFormat::IA88 : formats[size];
		renderer.SetColorFramebuffer(words[1] & 0xffffff, (words[0] & 1023) + 1, target);
	}

	void N64CommandProcessor::HandleSetMaskImage(const uint32_t* words)
	{
		unsigned addr = words[1] & 0xffffff;
		renderer.SetDepthFramebuffer(addr);
	}

	void N64CommandProcessor::HandleSetScissor(const uint32_t* words)
	{
		scissor_state.xlo = (words[0] >> 12) & 0xfff;
		scissor_state.xhi = (words[1] >> 12) & 0xfff;
		scissor_state.ylo = (words[0] >> 0) & 0xfff;
		scissor_state.yhi = (words[1] >> 0) & 0xfff;

		STATE_MASK(static_state.flags, bool(words[1] & (1 << 25)), RASTERIZATION_INTERLACE_FIELD_BIT);
		STATE_MASK(static_state.flags, bool(words[1] & (1 << 24)), RASTERIZATION_INTERLACE_KEEP_ODD_BIT);
		renderer.set_scissor_state(scissor_state);
		renderer.SetStaticRasterizationState(static_state);
	}

	void N64CommandProcessor::HandleSetOtherModes(const uint32_t* words)
	{
		STATE_MASK(static_state.flags, bool(words[0] & (1 << 19)), RASTERIZATION_PERSPECTIVE_CORRECT_BIT);
		STATE_MASK(static_state.flags, bool(words[0] & (1 << 18)), RASTERIZATION_DETAIL_LOD_ENABLE_BIT);
		STATE_MASK(static_state.flags, bool(words[0] & (1 << 17)), RASTERIZATION_SHARPEN_LOD_ENABLE_BIT);
		STATE_MASK(static_state.flags, bool(words[0] & (1 << 16)), RASTERIZATION_TEX_LOD_ENABLE_BIT);
		STATE_MASK(static_state.flags, bool(words[0] & (1 << 15)), RASTERIZATION_TLUT_BIT);
		STATE_MASK(static_state.flags, bool(words[0] & (1 << 14)), RASTERIZATION_TLUT_TYPE_BIT);
		STATE_MASK(static_state.flags, bool(words[0] & (1 << 13)), RASTERIZATION_SAMPLE_MODE_BIT);
		STATE_MASK(static_state.flags, bool(words[0] & (1 << 12)), RASTERIZATION_SAMPLE_MID_TEXEL_BIT);
		STATE_MASK(static_state.flags, bool(words[0] & (1 << 11)), RASTERIZATION_BILERP_0_BIT);
		STATE_MASK(static_state.flags, bool(words[0] & (1 << 10)), RASTERIZATION_BILERP_1_BIT);
		STATE_MASK(static_state.flags, bool(words[0] & (1 << 9)), RASTERIZATION_CONVERT_ONE_BIT);
		STATE_MASK(depth_blend.flags, bool(words[1] & (1 << 14)), DEPTH_BLEND_FORCE_BLEND_BIT);
		STATE_MASK(static_state.flags, bool(words[1] & (1 << 13)), RASTERIZATION_ALPHA_CVG_SELECT_BIT);
		STATE_MASK(static_state.flags, bool(words[1] & (1 << 12)), RASTERIZATION_CVG_TIMES_ALPHA_BIT);
		STATE_MASK(depth_blend.flags, bool(words[1] & (1 << 7)), DEPTH_BLEND_COLOR_ON_COVERAGE_BIT);
		STATE_MASK(depth_blend.flags, bool(words[1] & (1 << 6)), DEPTH_BLEND_IMAGE_READ_ENABLE_BIT);
		STATE_MASK(depth_blend.flags, bool(words[1] & (1 << 5)), DEPTH_BLEND_DEPTH_UPDATE_BIT);
		STATE_MASK(depth_blend.flags, bool(words[1] & (1 << 4)), DEPTH_BLEND_DEPTH_TEST_BIT);
		STATE_MASK(static_state.flags, bool(words[1] & (1 << 3)), RASTERIZATION_AA_BIT);
		STATE_MASK(depth_blend.flags, bool(words[1] & (1 << 3)), DEPTH_BLEND_AA_BIT);

		STATE_MASK(static_state.flags, bool(words[1] & (1 << 1)), RASTERIZATION_ALPHA_TEST_DITHER_BIT);
		STATE_MASK(static_state.flags, bool(words[1] & (1 << 0)), RASTERIZATION_ALPHA_TEST_BIT);
		static_state.dither = (words[0] >> 4) & 0x0f;
		STATE_MASK(depth_blend.flags, RGBDitherMode(static_state.dither >> 2) != RGBDitherMode::Off, DEPTH_BLEND_DITHER_ENABLE_BIT);
		depth_blend.coverage_mode = static_cast<CoverageMode>((words[1] >> 8) & 3);
		depth_blend.z_mode = static_cast<ZMode>((words[1] >> 10) & 3);

		static_state.flags &= ~(RASTERIZATION_MULTI_CYCLE_BIT |
			RASTERIZATION_FILL_BIT |
			RASTERIZATION_COPY_BIT);
		depth_blend.flags &= ~DEPTH_BLEND_MULTI_CYCLE_BIT;

		switch(CycleType((words[0] >> 20) & 3)) {
			case CycleType::Cycle2:
				static_state.flags |= RASTERIZATION_MULTI_CYCLE_BIT;
				depth_blend.flags |= DEPTH_BLEND_MULTI_CYCLE_BIT;
				break;

			case CycleType::Fill:
				static_state.flags |= RASTERIZATION_FILL_BIT;
				break;

			case CycleType::Copy:
				static_state.flags |= RASTERIZATION_COPY_BIT;
				break;

			default:
				break;
		}

		depth_blend.blend_cycles[0].blend_1a = static_cast<BlendMode1A>((words[1] >> 30) & 3);
		depth_blend.blend_cycles[1].blend_1a = static_cast<BlendMode1A>((words[1] >> 28) & 3);
		depth_blend.blend_cycles[0].blend_1b = static_cast<BlendMode1B>((words[1] >> 26) & 3);
		depth_blend.blend_cycles[1].blend_1b = static_cast<BlendMode1B>((words[1] >> 24) & 3);
		depth_blend.blend_cycles[0].blend_2a = static_cast<BlendMode2A>((words[1] >> 22) & 3);
		depth_blend.blend_cycles[1].blend_2a = static_cast<BlendMode2A>((words[1] >> 20) & 3);
		depth_blend.blend_cycles[0].blend_2b = static_cast<BlendMode2B>((words[1] >> 18) & 3);
		depth_blend.blend_cycles[1].blend_2b = static_cast<BlendMode2B>((words[1] >> 16) & 3);

		renderer.SetStaticRasterizationState(static_state);
		renderer.SetDepthBlendState(depth_blend);
		renderer.SetEnablePrimitiveDepth(bool(words[1] & (1 << 2)));
	}

	void N64CommandProcessor::HandleSetTextureImage(const uint32_t* words)
	{
		auto fmt = TextureFormat((words[0] >> 21) & 7);
		auto size = TextureSize((words[0] >> 19) & 3);
		uint32_t width = (words[0] & 0x3ff) + 1;
		uint32_t addr = words[1] & 0x00ffffffu;

		texture_image.addr = addr;
		texture_image.width = width;
		texture_image.size = size;
		texture_image.fmt = fmt;
	}

	void N64CommandProcessor::HandleSetTile(const uint32_t* words)
	{
		uint32_t tile = (words[1] >> 24) & 7;

		TileMeta info = {};
		info.offset = ((words[0] >> 0) & 511) << 3;
		info.stride = ((words[0] >> 9) & 511) << 3;
		info.size = TextureSize((words[0] >> 19) & 3);
		info.fmt = TextureFormat((words[0] >> 21) & 7);

		info.palette = (words[1] >> 20) & 15;

		info.shift_s = (words[1] >> 0) & 15;
		info.mask_s = (words[1] >> 4) & 15;
		info.shift_t = (words[1] >> 10) & 15;
		info.mask_t = (words[1] >> 14) & 15;

		if(words[1] & (1 << 8)) {
			info.flags |= TILE_INFO_MIRROR_S_BIT;
		}
		if(words[1] & (1 << 9)) {
			info.flags |= TILE_INFO_CLAMP_S_BIT;
		}
		if(words[1] & (1 << 18)) {
			info.flags |= TILE_INFO_MIRROR_T_BIT;
		}
		if(words[1] & (1 << 19)) {
			info.flags |= TILE_INFO_CLAMP_T_BIT;
		}

		if(info.mask_s > 10) {
			info.mask_s = 10;
		} else if(info.mask_s == 0) {
			info.flags |= TILE_INFO_CLAMP_S_BIT;
		}

		if(info.mask_t > 10) {
			info.mask_t = 10;
		} else if(info.mask_t == 0) {
			info.flags |= TILE_INFO_CLAMP_T_BIT;
		}

		renderer.set_tile(tile, info);
	}

	void N64CommandProcessor::HandleLoadTile(const uint32_t* words)
	{
		uint32_t tile = (words[1] >> 24) & 7;

		LoadTileInfo info = {};

		info.tex_addr = texture_image.addr;
		info.tex_width = texture_image.width;
		info.fmt = texture_image.fmt;
		info.size = texture_image.size;
		info.slo = (words[0] >> 12) & 0xfff;
		info.shi = (words[1] >> 12) & 0xfff;
		info.tlo = (words[0] >> 0) & 0xfff;
		info.thi = (words[1] >> 0) & 0xfff;
		info.mode = UploadMode::Tile;

		renderer.load_tile(tile, info);
	}

	void N64CommandProcessor::HandleLoadTlut(const uint32_t* words)
	{
		uint32_t tile = (words[1] >> 24) & 7;

		LoadTileInfo info = {};

		info.tex_addr = texture_image.addr;
		info.tex_width = texture_image.width;
		info.fmt = texture_image.fmt;
		info.size = texture_image.size;
		info.slo = (words[0] >> 12) & 0xfff;
		info.shi = (words[1] >> 12) & 0xfff;
		info.tlo = (words[0] >> 0) & 0xfff;
		info.thi = (words[1] >> 0) & 0xfff;
		info.mode = UploadMode::TLUT;

		renderer.load_tile(tile, info);
	}

	void N64CommandProcessor::HandleLoadBlock(const uint32_t* words)
	{
		uint32_t tile = (words[1] >> 24) & 7;

		LoadTileInfo info = {};

		info.tex_addr = texture_image.addr;
		info.tex_width = texture_image.width;
		info.fmt = texture_image.fmt;
		info.size = texture_image.size;
		info.slo = (words[0] >> 12) & 0xfff;
		info.shi = (words[1] >> 12) & 0xfff;
		info.tlo = (words[0] >> 0) & 0xfff;
		info.thi = (words[1] >> 0) & 0xfff;
		info.mode = UploadMode::Block;

		renderer.load_tile(tile, info);
	}

	void N64CommandProcessor::HandleSetTileSize(const uint32_t* words)
	{
		uint32_t tile = (words[1] >> 24) & 7;
		auto slo = (words[0] >> 12) & 0xfff;
		auto shi = (words[1] >> 12) & 0xfff;
		auto tlo = (words[0] >> 0) & 0xfff;
		auto thi = (words[1] >> 0) & 0xfff;
		renderer.set_tile_size(tile, slo, shi, tlo, thi);
	}

	void N64CommandProcessor::HandleSetCombine(const uint32_t* words)
	{
		static_state.combiner[0].rgb.muladd = static_cast<RGBMulAdd>((words[0] >> 20) & 0xf);
		static_state.combiner[0].rgb.mul = static_cast<RGBMul>((words[0] >> 15) & 0x1f);
		static_state.combiner[0].rgb.mulsub = static_cast<RGBMulSub>((words[1] >> 28) & 0xf);
		static_state.combiner[0].rgb.add = static_cast<RGBAdd>(words[1] >> 15 & 0x7);

		static_state.combiner[0].alpha.muladd = static_cast<AlphaAddSub>((words[0] >> 12) & 0x7);
		static_state.combiner[0].alpha.mulsub = static_cast<AlphaAddSub>((words[1] >> 12) & 0x7);
		static_state.combiner[0].alpha.mul = static_cast<AlphaMul>((words[0] >> 9) & 0x7);
		static_state.combiner[0].alpha.add = static_cast<AlphaAddSub>((words[1] >> 9) & 0x7);

		static_state.combiner[1].rgb.muladd = static_cast<RGBMulAdd>((words[0] >> 5) & 0xf);
		static_state.combiner[1].rgb.mul = static_cast<RGBMul>((words[0] >> 0) & 0x1f);
		static_state.combiner[1].rgb.mulsub = static_cast<RGBMulSub>((words[1] >> 24) & 0xf);
		static_state.combiner[1].rgb.add = static_cast<RGBAdd>(words[1] >> 6 & 0x7);

		static_state.combiner[1].alpha.muladd = static_cast<AlphaAddSub>((words[1] >> 21) & 0x7);
		static_state.combiner[1].alpha.mulsub = static_cast<AlphaAddSub>((words[1] >> 3) & 0x7);
		static_state.combiner[1].alpha.mul = static_cast<AlphaMul>((words[1] >> 18) & 0x7);
		static_state.combiner[1].alpha.add = static_cast<AlphaAddSub>((words[1] >> 0) & 0x7);

		renderer.SetStaticRasterizationState(static_state);
	}

	void N64CommandProcessor::HandleSetBlendColor(const uint32_t* words)
	{
		renderer.set_blend_color(words[1]);
	}

	void N64CommandProcessor::HandleSetEnvColor(const uint32_t* words)
	{
		renderer.set_env_color(words[1]);
	}

	void N64CommandProcessor::HandleSetFogColor(const uint32_t* words)
	{
		renderer.set_fog_color(words[1]);
	}

	void N64CommandProcessor::HandleSetPrimColor(const uint32_t* words)
	{
		uint8_t prim_min_level = (words[0] >> 8) & 31;
		uint8_t prim_level_frac = (words[0] >> 0) & 0xff;
		renderer.SetPrimitiveColor(prim_min_level, prim_level_frac, words[1]);
	}

	void N64CommandProcessor::HandleSetFillColor(const uint32_t* words)
	{
		renderer.set_fill_color(words[1]);
	}

	void N64CommandProcessor::DrawRectangle(const uint32_t* words)
	{
		const uint32_t op = (words[0] >> 24) & 63;
		const bool fill = op == 0x36;
		const bool transpose = op == 0x25;
		const bool copy = (static_state.flags & RASTERIZATION_COPY_BIT) != 0;
		TriangleSetup setup {};
		// Rectangle coordinates use quarter pixels. Copy and fill include
		// the last scanline, while the other cycle types stop at its edge.
		setup.xh = ((words[1] >> 12) & 4095) << 13;
		setup.xl = setup.xm = ((words[0] >> 12) & 4095) << 13;
		setup.yh = words[1] & 4095;
		setup.yl = words[0] & 4095;
		if(copy || (static_state.flags & RASTERIZATION_FILL_BIT)) {
			setup.yl |= 3;
		}
		setup.ym = setup.yl;
		setup.flags = TRIANGLE_SETUP_FLIP_BIT;
		if(fill || transpose || quirks.u.options.native_resolution_tex_rect) {
			setup.flags |= TRIANGLE_SETUP_DISABLE_UPSCALING_BIT;
		}
		if(fill) {
			renderer.DrawFlatPrimitive(setup);
			return;
		}

		setup.tile = (words[1] >> 24) & 7;
		if(copy) {
			setup.flags |= TRIANGLE_SETUP_SKIP_XFRAC_BIT;
		}
		if(quirks.u.options.native_texture_lod) {
			setup.flags |= TRIANGLE_SETUP_NATIVE_LOD_BIT;
		}
		AttributeSetup attr {};
		attr.s = static_cast<int32_t>(words[2] & 0xffff0000);
		attr.t = static_cast<int32_t>(words[2] << 16);
		const int32_t ds = sext<16>(words[3] >> 16) * 2048;
		const int32_t dt = sext<16>(words[3] & 0xffff) * 2048;
		if(transpose) {
			attr.dtdx = dt;
			attr.dsde = attr.dsdy = ds;
		} else {
			attr.dsdx = ds;
			attr.dtde = attr.dtdy = dt;
		}
		renderer.DrawShadedPrimitive(setup, attr);
	}

	void N64CommandProcessor::HandleSetPrimDepth(const uint32_t* words)
	{
		renderer.SetPrimitiveDepth((words[1] >> 16) & 0xffff, words[1] & 0xffff);
	}

	void N64CommandProcessor::HandleSetConvert(const uint32_t* words)
	{
		uint64_t merged = (uint64_t(words[0]) << 32) | words[1];

		uint16_t k5 = (merged >> 0) & 0x1ff;
		uint16_t k4 = (merged >> 9) & 0x1ff;
		uint16_t k3 = (merged >> 18) & 0x1ff;
		uint16_t k2 = (merged >> 27) & 0x1ff;
		uint16_t k1 = (merged >> 36) & 0x1ff;
		uint16_t k0 = (merged >> 45) & 0x1ff;
		renderer.set_convert(k0, k1, k2, k3, k4, k5);
	}

	void N64CommandProcessor::HandleSetKeyGb(const uint32_t* words)
	{
		uint32_t g_width = (words[0] >> 12) & 0xfff;
		uint32_t b_width = (words[0] >> 0) & 0xfff;
		uint32_t g_center = (words[1] >> 24) & 0xff;
		uint32_t g_scale = (words[1] >> 16) & 0xff;
		uint32_t b_center = (words[1] >> 8) & 0xff;
		uint32_t b_scale = (words[1] >> 0) & 0xff;
		renderer.set_color_key(1, g_width, g_center, g_scale);
		renderer.set_color_key(2, b_width, b_center, b_scale);
	}

	void N64CommandProcessor::HandleSetKeyR(const uint32_t* words)
	{
		uint32_t r_width = (words[1] >> 16) & 0xfff;
		uint32_t r_center = (words[1] >> 8) & 0xff;
		uint32_t r_scale = (words[1] >> 0) & 0xff;
		renderer.set_color_key(0, r_width, r_center, r_scale);
	}

	void N64CommandProcessor::HandleSyncLoad(const uint32_t*)
	{
	}
	void N64CommandProcessor::HandleSyncPipe(const uint32_t*)
	{
	}
	void N64CommandProcessor::HandleSyncTile(const uint32_t*)
	{
	}

	void N64CommandProcessor::EnqueueCommandInner(unsigned num_words, const uint32_t* words)
	{
		if(single_threaded_processing) {
			EnqueueCommandDirect(num_words, words);
		} else {
			ring.EnqueueCommand(num_words, words);
		}
	}

	void N64CommandProcessor::EnqueueCommand(unsigned num_words, const uint32_t* words)
	{
		if(dump_writer && !dump_in_command_list) {
			WaitForTimeline(SignalTimeline());
			dump_writer->flush_dram(BeginReadRdram(), uint32_t(rdram_size));
			dump_writer->flush_hidden_dram(BeginReadHiddenRdram(), uint32_t(hidden_rdram->get_create_info().size));
			dump_in_command_list = true;
		}

		const Op op = Op((words[0] >> 24) & 63);
		if(op == Op::SyncFull) {
			// MetaSignalTimeline flushes the renderer itself. Wait for its memory
			// writes before the DP interrupt, without queueing a second flush.
			WaitForTimeline(SignalTimeline());
		} else {
			EnqueueCommandInner(num_words, words);
		}

		if(dump_writer) {
			if(op == Op::SyncFull) {
				dump_writer->signal_complete();
				dump_in_command_list = false;
			} else {
				dump_writer->emit_command(uint32_t(op), words, num_words);
			}
		}
	}

	void N64CommandProcessor::EnqueueCommandDirect(unsigned, const uint32_t* words)
	{
		using CommandFunc = void (N64CommandProcessor::*)(const uint32_t* words);
		static const CommandFunc funcs[64 - 0x26] = {
			&N64CommandProcessor::HandleSyncLoad,
			&N64CommandProcessor::HandleSyncPipe,
			/* 0x28 */ &N64CommandProcessor::HandleSyncTile,
			&N64CommandProcessor::HandleSyncFull,
			&N64CommandProcessor::HandleSetKeyGb,
			&N64CommandProcessor::HandleSetKeyR,
			/* 0x2c */ &N64CommandProcessor::HandleSetConvert,
			&N64CommandProcessor::HandleSetScissor,
			&N64CommandProcessor::HandleSetPrimDepth,
			&N64CommandProcessor::HandleSetOtherModes,
			/* 0x30 */ &N64CommandProcessor::HandleLoadTlut,
			nullptr,
			&N64CommandProcessor::HandleSetTileSize,
			&N64CommandProcessor::HandleLoadBlock,
			/* 0x34 */ &N64CommandProcessor::HandleLoadTile,
			&N64CommandProcessor::HandleSetTile,
			nullptr, // Fill rectangles share the textured rectangle decoder.
			&N64CommandProcessor::HandleSetFillColor,
			/* 0x38 */ &N64CommandProcessor::HandleSetFogColor,
			&N64CommandProcessor::HandleSetBlendColor,
			&N64CommandProcessor::HandleSetPrimColor,
			&N64CommandProcessor::HandleSetEnvColor,
			/* 0x3c */ &N64CommandProcessor::HandleSetCombine,
			&N64CommandProcessor::HandleSetTextureImage,
			&N64CommandProcessor::HandleSetMaskImage,
			&N64CommandProcessor::HandleSetColorImage,
		};

		unsigned op = (words[0] >> 24) & 63;
		switch(Op(op)) {
			case Op::MetaSignalTimeline: {
				renderer.FlushAndSignal();
				uint64_t val = words[1] | (uint64_t(words[2]) << 32);
				CoherencyOperation signal_op;
				signal_op.timeline_value = val;
				timeline_worker.push(std::move(signal_op));
				break;
			}

			case Op::MetaFlush: {
				renderer.FlushAndSignal();
				break;
			}

			case Op::MetaIdle: {
				renderer.NotifyIdleCommandThread();
				break;
			}

			case Op::MetaSetQuirks: {
				quirks.u.words[0] = words[1];
				break;
			}

			default:
				if(op >= 8 && op <= 15) {
					DrawTriangle(words);
				} else if(op == 0x24 || op == 0x25 || op == 0x36) {
					DrawRectangle(words);
				} else if(op >= 0x26 && funcs[op - 0x26]) {
					(this->*funcs[op - 0x26])(words);
				}
				break;
		}
	}

	void N64CommandProcessor::SetQuirks(const Quirks& quirks_)
	{
		const uint32_t words[2] = {
			uint32_t(Op::MetaSetQuirks) << 24u,
			quirks_.u.words[0],
		};
		EnqueueCommandInner(2, words);
	}

	void N64CommandProcessor::SetViRegister(VIRegister reg, uint32_t value)
	{
		vi.SetViRegister(reg, value);
		if(dump_writer) {
			dump_writer->SetViRegister(uint32_t(reg), value);
		}
	}

	void N64CommandProcessor::BeginViRegisterPerScanline(N64Scanout::PerScanlineRegisterFlags vi_flags)
	{
		vi.BeginViRegisterPerScanline(vi_flags);
	}

	void N64CommandProcessor::SetViRegisterForScanline(N64Scanout::PerScanlineRegisterBits reg, uint32_t value)
	{
		vi.SetViRegisterForScanline(reg, value);
	}

	void N64CommandProcessor::LatchViRegisterForScanline(unsigned vi_line)
	{
		vi.LatchViRegisterForScanline(vi_line);
	}

	void N64CommandProcessor::EndViRegisterPerScanline()
	{
		vi.EndViRegisterPerScanline();
	}

	void* N64CommandProcessor::BeginReadRdram()
	{
		if(rdram) {
			return device.map_host_buffer(*rdram, MEMORY_ACCESS_READ_BIT);
		} else {
			return nullptr;
		}
	}

	void N64CommandProcessor::EndWriteRdram()
	{
		if(rdram) {
			device.unmap_host_buffer(*rdram, MEMORY_ACCESS_WRITE_BIT);
		}
	}

	void* N64CommandProcessor::BeginReadHiddenRdram()
	{
		return device.map_host_buffer(*hidden_rdram, MEMORY_ACCESS_READ_BIT);
	}

	void N64CommandProcessor::EndWriteHiddenRdram()
	{
		device.unmap_host_buffer(*hidden_rdram, MEMORY_ACCESS_WRITE_BIT);
	}

	size_t N64CommandProcessor::GetRdramSize() const
	{
		if(is_host_coherent) {
			return rdram->get_create_info().size;
		} else {
			return rdram->get_create_info().size / 2;
		}
	}

	size_t N64CommandProcessor::GetHiddenRdramSize() const
	{
		return hidden_rdram->get_create_info().size;
	}

	void* N64CommandProcessor::GetTmem()
	{
		return device.map_host_buffer(*tmem, MEMORY_ACCESS_READ_BIT);
	}

	void N64CommandProcessor::idle()
	{
		WaitForTimeline(SignalTimeline());
	}

	void N64CommandProcessor::flush()
	{
		const uint32_t words[1] = {
			uint32_t(Op::MetaFlush) << 24,
		};
		EnqueueCommandInner(1, words);
	}

	uint64_t N64CommandProcessor::SignalTimeline()
	{
		timeline_value++;

		const uint32_t words[3] = {
			uint32_t(Op::MetaSignalTimeline) << 24,
			uint32_t(timeline_value),
			uint32_t(timeline_value >> 32),
		};
		EnqueueCommandInner(3, words);

		return timeline_value;
	}

	void N64CommandProcessor::WaitForTimeline(uint64_t index)
	{
		Vulkan::QueryPoolHandle start_ts, end_ts;
		if(measure_stall_time) {
			start_ts = device.write_calibrated_timestamp();
		}
		timeline_worker.wait([this, index]() -> bool {
			return thread_timeline_value >= index;
		});
		if(measure_stall_time) {
			end_ts = device.write_calibrated_timestamp();
			device.register_time_interval("RDP CPU", std::move(start_ts), std::move(end_ts), "wait-for-timeline");
		}
	}

	Vulkan::ImageHandle N64CommandProcessor::scanout(const ScanoutOptions& opts, VkImageLayout target_layout)
	{
		Vulkan::QueryPoolHandle start_ts, end_ts;
		DrainCommandRing();

		if(dump_writer) {
			WaitForTimeline(SignalTimeline());
			dump_writer->flush_dram(BeginReadRdram(), uint32_t(rdram_size));
			dump_writer->flush_hidden_dram(BeginReadHiddenRdram(), uint32_t(hidden_rdram->get_create_info().size));
			dump_writer->end_frame();
		}

		// Block idle callbacks triggering while we're doing this.
		renderer.LockCommandProcessing();
		{
			renderer.FlushAndSignal();
			if(!is_host_coherent) {
				unsigned offset, length;
				vi.ScanoutMemoryRange(offset, length);
				renderer.ResolveCoherencyExternal(offset, length);
			}
		}
		renderer.UnlockCommandProcessing();

		auto scanout = vi.scanout(target_layout, opts, renderer.GetScalingFactor());
		return scanout;
	}

	Vulkan::ImageHandle N64CommandProcessor::scanout(const ScanoutOptions& opts)
	{
		return scanout(opts, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
	}

	void N64CommandProcessor::DrainCommandRing()
	{
		Vulkan::QueryPoolHandle start_ts, end_ts;
		if(timestamp) {
			start_ts = device.write_calibrated_timestamp();
		}
		ring.drain();
		if(timestamp) {
			end_ts = device.write_calibrated_timestamp();
			device.register_time_interval("RDP CPU", std::move(start_ts), std::move(end_ts), "drain-command-ring");
		}
	}

	void N64CommandProcessor::ScanoutAsyncBuffer(VIScanoutBuffer& buffer, const ScanoutOptions& opts)
	{
		auto handle = scanout(opts, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
		if(!handle) {
			buffer.width = 0;
			buffer.height = 0;
			buffer.fence.reset();
			return;
		}

		buffer.width = handle->get_width();
		buffer.height = handle->get_height();

		Vulkan::BufferCreateInfo info = {};
		info.size = buffer.width * buffer.height * sizeof(uint32_t);
		info.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
		info.domain = Vulkan::BufferDomain::CachedHost;
		if(!buffer.buffer || buffer.buffer->get_create_info().size < info.size) {
			buffer.buffer = device.create_buffer(info);
		}

		auto cmd = device.request_command_buffer();
		cmd->copy_image_to_buffer(*buffer.buffer, *handle, 0, {}, { buffer.width, buffer.height, 1 }, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 });
		cmd->barrier(VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_HOST_READ_BIT);

		buffer.fence.reset();
		device.submit(cmd, &buffer.fence);
	}

	void N64CommandProcessor::ScanoutSync(std::vector<RGBA>& colors, unsigned& width, unsigned& height,
		const ScanoutOptions& opts)
	{
		VIScanoutBuffer scanout;
		ScanoutAsyncBuffer(scanout, opts);

		if(!scanout.width || !scanout.height) {
			width = 0;
			height = 0;
			colors.clear();
			return;
		}

		width = scanout.width;
		height = scanout.height;
		colors.resize(width * height);

		scanout.fence->wait();
		memcpy(colors.data(), device.map_host_buffer(*scanout.buffer, Vulkan::MEMORY_ACCESS_READ_BIT), width * height * sizeof(uint32_t));
		device.unmap_host_buffer(*scanout.buffer, Vulkan::MEMORY_ACCESS_READ_BIT);
	}

	void N64CommandProcessor::FenceExecutor::notify_work_locked(const CoherencyOperation& work)
	{
		if(work.timeline_value) {
			*value = work.timeline_value;
		}
	}

	bool N64CommandProcessor::FenceExecutor::is_sentinel(const CoherencyOperation& work) const
	{
		return !work.fence && !work.timeline_value;
	}

	static void masked_memcpy(uint8_t* __restrict dst,
		const uint8_t* __restrict data_src,
		const uint8_t* __restrict masked_src,
		size_t size)
	{
#if defined(__SSE2__)
		for(size_t i = 0; i < size; i += 16) {
			__m128i data = _mm_loadu_si128(reinterpret_cast<const __m128i*>(data_src + i));
			__m128i mask = _mm_loadu_si128(reinterpret_cast<const __m128i*>(masked_src + i));
			_mm_maskmoveu_si128(data, mask, reinterpret_cast<char*>(dst + i));
		}
#else
		auto* __restrict data32 = reinterpret_cast<const uint32_t*>(data_src);
		auto* __restrict mask32 = reinterpret_cast<const uint32_t*>(masked_src);
		auto* __restrict dst32 = reinterpret_cast<uint32_t*>(dst);
		auto size32 = size >> 2;

		for(size_t i = 0; i < size32; i++) {
			auto mask = mask32[i];
			if(mask == ~0u) {
				dst32[i] = data32[i];
			} else if(mask) {
				// Fairly rare path.
				for(unsigned j = 0; j < 4; j++) {
					if(masked_src[4 * i + j]) {
						dst[4 * i + j] = data_src[4 * i + j];
					}
				}
			}
		}
#endif
	}

	void N64CommandProcessor::FenceExecutor::perform_work(CoherencyOperation& work)
	{
		if(work.fence) {
			work.fence->wait();
		}

		if(work.unlock_cookie) {
			work.unlock_cookie->fetch_sub(1, std::memory_order_relaxed);
		}

		if(work.src) {
			for(auto& copy : work.copies) {
				auto* mapped_data = static_cast<uint8_t*>(device->map_host_buffer(*work.src, MEMORY_ACCESS_READ_BIT, copy.src_offset, copy.size));
				auto* mapped_mask = static_cast<uint8_t*>(device->map_host_buffer(*work.src, MEMORY_ACCESS_READ_BIT, copy.mask_offset, copy.size));
				masked_memcpy(work.dst + copy.dst_offset, mapped_data, mapped_mask, copy.size);
				for(unsigned i = 0; i < copy.counters; i++) {
					unsigned val = copy.counter_base[i].fetch_sub(1, std::memory_order_release);
					(void)val;
					assert(val > 0);
				}
			}

#ifdef __SSE2__
			_mm_mfence();
#endif
		}
	}

	void N64CommandProcessor::EnqueueCoherencyOperation(CoherencyOperation&& op)
	{
		timeline_worker.push(std::move(op));
	}
}
