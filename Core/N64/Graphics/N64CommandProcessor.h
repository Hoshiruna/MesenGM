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

#pragma once

#include <memory>
#include <thread>
#include <queue>
#include "device.hpp"
#include "N64Scanout.h"
#include "N64Rasterizer.h"
#include "N64RdpTypes.h"
#include "N64CommandRing.h"
#include "N64GpuWorker.h"
#include "N64RdpTrace.h"

namespace N64Gpu
{
	struct RGBA
	{
		uint8_t r, g, b, a;
	};

	enum CommandProcessorFlagBits
	{
		COMMAND_PROCESSOR_FLAG_HOST_VISIBLE_HIDDEN_RDRAM_BIT = 1 << 0,
		COMMAND_PROCESSOR_FLAG_HOST_VISIBLE_TMEM_BIT = 1 << 1,
		COMMAND_PROCESSOR_FLAG_UPSCALING_2X_BIT = 1 << 2,
		COMMAND_PROCESSOR_FLAG_UPSCALING_4X_BIT = 1 << 3,
		COMMAND_PROCESSOR_FLAG_UPSCALING_8X_BIT = 1 << 4,
		COMMAND_PROCESSOR_FLAG_SUPER_SAMPLED_READ_BACK_BIT = 1 << 5,
		COMMAND_PROCESSOR_FLAG_SUPER_SAMPLED_DITHER_BIT = 1 << 6
	};
	using CommandProcessorFlags = uint32_t;

	struct CoherencyCopy
	{
		size_t src_offset = 0;
		size_t mask_offset = 0;
		size_t dst_offset = 0;
		size_t size = 0;
		std::atomic_uint32_t* counter_base = nullptr;
		unsigned counters = 0;
	};

	struct CoherencyOperation
	{
		Vulkan::Fence fence;
		uint64_t timeline_value = 0;

		uint8_t* dst = nullptr;
		const Vulkan::Buffer* src = nullptr;
		std::vector<CoherencyCopy> copies;
		std::atomic_uint32_t* unlock_cookie = nullptr;
	};

	// These options control various behavior when upscaling to workaround glitches which arise naturally as part of upscaling.
	struct Quirks
	{
		inline Quirks()
		{
			u.options.native_resolution_tex_rect = true;
			u.options.native_texture_lod = false;
		}

		inline void set_native_resolution_tex_rect(bool enable)
		{
			u.options.native_resolution_tex_rect = enable;
		}

		inline void set_native_texture_lod(bool enable)
		{
			u.options.native_texture_lod = enable;
		}

		union
		{
			struct Opts
			{
				// If true, force TEX_RECT and TEX_RECT_FLIP to render without upscaling.
				// Works around bilinear filtering bugs in Cycle1/Cycle2 mode where game assumed 1:1 pixel transfer.
				bool native_resolution_tex_rect;

				// Forces LOD to be computed as 1x upscale.
				// Fixes content which relies on LOD computation to select textures in clever ways.
				bool native_texture_lod;
			} options;
			uint32_t words[1];
		} u;
	};

	class N64CommandProcessor
	{
	public:
		N64CommandProcessor(Vulkan::Device& device,
			void* rdram_ptr,
			size_t rdram_offset,
			size_t rdram_size,
			size_t hidden_rdram_size,
			CommandProcessorFlags flags);

		~N64CommandProcessor();

		void SetValidationInterface(ValidationInterface* iface);

		bool DeviceIsSupported() const;

		// Synchronization.
		void flush();
		uint64_t SignalTimeline();
		void WaitForTimeline(uint64_t index);
		void idle();
		void begin_frame_context();
		void ResetScanout() { vi.Reset(); }

		// Queues up state and drawing commands.
		void EnqueueCommand(unsigned num_words, const uint32_t* words);
		void EnqueueCommandDirect(unsigned num_words, const uint32_t* words);

		void SetQuirks(const Quirks& quirks);

		// Interact with memory.
		void* BeginReadRdram();
		void EndWriteRdram();
		void* BeginReadHiddenRdram();
		void EndWriteHiddenRdram();
		size_t GetRdramSize() const;
		size_t GetHiddenRdramSize() const;
		void* GetTmem();

		// Sets VI register
		void SetViRegister(VIRegister reg, uint32_t value);

		Vulkan::ImageHandle scanout(const ScanoutOptions& opts = {});
		void ScanoutSync(std::vector<RGBA>& colors, unsigned& width, unsigned& height, const ScanoutOptions& opts = {});
		void ScanoutAsyncBuffer(VIScanoutBuffer& buffer, const ScanoutOptions& opts = {});

		// Support for modifying certain registers per-scanline.
		// The idea is that before we scanout(), we use SetViRegister() to
		// set frame-global VI register state.
		// While scanning out, we can support changing some state, in particular HStart and XStart
		// which allows various raster effects ala HDMA.
		// For sanity's sake, scanout() reads all memory at once. A fully beam-raced implementation
		// would render out images every scanline, but that would cripple performance and it's questionable
		// how this is useful, especially on a 3D console. The only failure case of this style of implementation
		// would be if a demo attempted to modify VRAM *after* it has been scanned out, i.e. a write-after-read
		// hazard.

		// Latch registers are initialized to the values in SetViRegister() for each respective register.
		// After scanout(), the flags state is cleared to 0.
		void BeginViRegisterPerScanline(N64Scanout::PerScanlineRegisterFlags flags);
		void SetViRegisterForScanline(N64Scanout::PerScanlineRegisterBits reg, uint32_t value);

		// Between BeginViRegisterPerScanline() and scanout(), line must be monotonically increasing,
		// or the call is ignored. Initial value for the line counter is 0
		// (to set parameters for line 0, use global VI register state).
		// Currently set registers in SetViRegisterForScanline() are considered to be the active VI register
		// values starting with VI line "vi_line", until the bottom of the frame or a new vi_line is set.
		// Register state is assumed to have been fixed from the last latched scanline up until vi_line.
		//
		// The units used for this value matches the hardware YStart registers,
		// i.e. the first active scanline is not 0, but VI_H_OFFSET_{NTSC,PAL}.
		// For every scanned line, vi_line should increment by 2.
		// vi_line must be less than VI_V_END_MAX (really, VI_V_END_{NTSC,PAL}), or it is ignored.
		void LatchViRegisterForScanline(unsigned vi_line);

		// Assumes that scanline register state does not change until end of frame.
		// Must be called before scanout(), or all per-scanline register state is ignored for the scanout.
		void EndViRegisterPerScanline();

		// Intended flow is something like:
		// SetViRegister(reg, value0) // value0 used for line [0, 99]
		// BeginViRegisterPerScanline(flags);
		// SetViRegisterForScanline(reg, value1); // value1 used for line [100, 199]
		// LatchViRegisterForScanline(100);
		// SetViRegisterForScanline(reg, value2);
		// LatchViRegisterForScanline(200); // value2 used for line [200, VBlank]
		// EndViRegisterPerScanline();
		// scanout();

	private:
		Vulkan::Device& device;
		Vulkan::BufferHandle rdram;
		Vulkan::BufferHandle hidden_rdram;
		Vulkan::BufferHandle tmem;
		size_t rdram_offset;
		size_t rdram_size;
		CommandProcessorFlags flags;
		std::unique_ptr<ShaderBank> shader_bank;

		// Tear-down order is important here.
		N64Rasterizer renderer;
		N64Scanout vi;
		N64CommandRing ring;

		void ClearHiddenRdram();
		void clear_tmem();
		void clear_buffer(Vulkan::Buffer& buffer, uint32_t value);
		void InitRenderer();
		void EnqueueCommandInner(unsigned num_words, const uint32_t* words);

		Vulkan::ImageHandle scanout(const ScanoutOptions& opts, VkImageLayout target_layout);

		void DrawTriangle(const uint32_t* words);
		void DrawRectangle(const uint32_t* words);
		void HandleSyncLoad(const uint32_t* words);
		void HandleSyncPipe(const uint32_t* words);
		void HandleSyncTile(const uint32_t* words);
		void HandleSyncFull(const uint32_t* words);
		void HandleSetKeyGb(const uint32_t* words);
		void HandleSetKeyR(const uint32_t* words);
		void HandleSetConvert(const uint32_t* words);
		void HandleSetScissor(const uint32_t* words);
		void HandleSetPrimDepth(const uint32_t* words);
		void HandleSetOtherModes(const uint32_t* words);
		void HandleLoadTlut(const uint32_t* words);
		void HandleSetTileSize(const uint32_t* words);
		void HandleLoadBlock(const uint32_t* words);
		void HandleLoadTile(const uint32_t* words);
		void HandleSetTile(const uint32_t* words);
		void HandleSetFillColor(const uint32_t* words);
		void HandleSetFogColor(const uint32_t* words);
		void HandleSetBlendColor(const uint32_t* words);
		void HandleSetPrimColor(const uint32_t* words);
		void HandleSetEnvColor(const uint32_t* words);
		void HandleSetCombine(const uint32_t* words);
		void HandleSetTextureImage(const uint32_t* words);
		void HandleSetMaskImage(const uint32_t* words);
		void HandleSetColorImage(const uint32_t* words);

		ScissorState scissor_state = {};
		StaticRasterizationState static_state = {};
		DepthBlendState depth_blend = {};

		struct
		{
			uint32_t addr;
			uint32_t width;
			TextureFormat fmt;
			TextureSize size;
		} texture_image = {};

		uint64_t timeline_value = 0;
		uint64_t thread_timeline_value = 0;

		struct FenceExecutor
		{
			explicit inline FenceExecutor(Vulkan::Device* device_, uint64_t* ptr)
				: device(device_), value(ptr)
			{
			}

			Vulkan::Device* device;
			uint64_t* value;
			bool is_sentinel(const CoherencyOperation& work) const;
			void perform_work(CoherencyOperation& work);
			void notify_work_locked(const CoherencyOperation& work);
		};
		WorkerThread<CoherencyOperation, FenceExecutor> timeline_worker;

		uint8_t* host_rdram = nullptr;
		bool measure_stall_time = false;
		bool single_threaded_processing = false;
		bool is_supported = false;
		bool is_host_coherent = true;
		bool timestamp = false;

		friend class N64Rasterizer;

		void EnqueueCoherencyOperation(CoherencyOperation&& op);
		void DrainCommandRing();
		void DecodeTriangleSetup(TriangleSetup& setup, const uint32_t* words) const;

		Quirks quirks;

		std::unique_ptr<RDPDumpWriter> dump_writer;
		bool dump_in_command_list = false;
	};
}
