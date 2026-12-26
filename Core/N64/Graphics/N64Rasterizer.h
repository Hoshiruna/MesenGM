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

#include "N64RdpState.h"
#include "device.hpp"
#include "N64RdpTypes.h"
#include "N64GpuWorker.h"
#include <unordered_set>

namespace N64Gpu
{
	struct CoherencyOperation;

	struct SyncObject
	{
		Vulkan::Fence fence;
	};

	enum class FBFormat : uint32_t
	{
		I4 = 0,
		I8 = 1,
		RGBA5551 = 2,
		IA88 = 3,
		RGBA8888 = 4
	};

	enum class UploadMode : uint32_t
	{
		Tile = 0,
		TLUT = 1,
		Block = 2
	};

	struct LoadTileInfo
	{
		uint32_t tex_addr;
		uint32_t tex_width;
		uint16_t slo, tlo, shi, thi;
		TextureFormat fmt;
		TextureSize size;
		UploadMode mode;
	};

	class N64CommandProcessor;

	struct RendererOptions
	{
		unsigned upscaling_factor = 1;
		bool super_sampled_readback = false;
		bool super_sampled_readback_dither = false;
	};

	enum class ValidationError
	{
		Fill4bpp,
		LoadTile4bpp,
		InvalidMultilineLoadTlut,
		FillDepthTest,
		FillDepthWrite,
		FillImageReadEnable,
		Copy32bpp
	};

	class ValidationInterface
	{
	public:
		virtual ~ValidationInterface() = default;
		// Validation errors may be called from a thread as errors are encountered.
		// Reports situations that would cause fatal error on a real RDP.
		// We only opt to report these situations rather than deliberately crashing the renderer.
		// Handling crashes is only relevant during development of N64 homebrew.
		virtual void report_rdp_crash(ValidationError err, const char* msg) = 0;
	};

	class N64Rasterizer : public Vulkan::DebugChannelInterface
	{
	public:
		explicit N64Rasterizer(N64CommandProcessor& processor);
		~N64Rasterizer();
		void set_device(Vulkan::Device* device);

		void SetValidationInterface(ValidationInterface* iface);

		// If coherent is false, RDRAM is a buffer split into data in lower half and writemask state in upper half, each part being size large.
		// offset must be 0 in this case.
		void SetRdram(Vulkan::Buffer* buffer, uint8_t* host_rdram, size_t offset, size_t size, bool coherent);
		void SetHiddenRdram(Vulkan::Buffer* buffer);
		void SetTmem(Vulkan::Buffer* buffer);
		void SetShaderBank(const ShaderBank* bank);

		bool InitRenderer(const RendererOptions& options);

		// setup may be mutated to apply various fixups to triangle setup.
		void DrawFlatPrimitive(TriangleSetup& setup);
		void DrawShadedPrimitive(TriangleSetup& setup, const AttributeSetup& attr);

		void SetColorFramebuffer(uint32_t addr, uint32_t width, FBFormat fmt);
		void SetDepthFramebuffer(uint32_t addr);

		void set_scissor_state(const ScissorState& state);
		void SetStaticRasterizationState(const StaticRasterizationState& state);
		void SetDepthBlendState(const DepthBlendState& state);

		void set_tile(uint32_t tile, const TileMeta& info);
		void set_tile_size(uint32_t tile, uint32_t slo, uint32_t shi, uint32_t tlo, uint32_t thi);
		void load_tile(uint32_t tile, const LoadTileInfo& info);
		void LoadTileIteration(uint32_t tile, const LoadTileInfo& info, uint32_t tmem_offset);

		void set_blend_color(uint32_t color);
		void set_fog_color(uint32_t color);
		void set_env_color(uint32_t color);
		void SetPrimitiveColor(uint8_t min_level, uint8_t prim_lod_frac, uint32_t color);
		void set_fill_color(uint32_t color);
		void SetPrimitiveDepth(uint16_t prim_depth, uint16_t prim_dz);
		void SetEnablePrimitiveDepth(bool enable);
		void set_convert(uint16_t k0, uint16_t k1, uint16_t k2, uint16_t k3, uint16_t k4, uint16_t k5);
		void set_color_key(unsigned component, uint32_t width, uint32_t center, uint32_t scale);

		// Called when the command thread has not seen any activity in a given period of time.
		// This is useful so we don't needlessly queue up work when we might as well kick it to the GPU.
		void NotifyIdleCommandThread();
		void FlushAndSignal();

		int ResolveShaderDefine(const char* name, const char* define) const;

		void ResolveCoherencyExternal(unsigned offset, unsigned length);
		void SubmitUpdateUpscaledDomainExternal(Vulkan::CommandBuffer& cmd,
			unsigned addr, unsigned pixels, unsigned pixel_size_log2);
		unsigned GetScalingFactor() const;

		const Vulkan::Buffer* GetUpscaledRdramBuffer() const;
		const Vulkan::Buffer* GetUpscaledHiddenRdramBuffer() const;

		void LockCommandProcessing();
		void UnlockCommandProcessing();

	private:
		N64CommandProcessor& processor;
		Vulkan::Device* device = nullptr;
		Vulkan::Buffer* rdram = nullptr;
		ValidationInterface* validation_iface = nullptr;

		Vulkan::BufferHandle upscaling_reference_rdram;
		Vulkan::BufferHandle upscaling_multisampled_rdram;
		Vulkan::BufferHandle upscaling_multisampled_hidden_rdram;

		void ValidateDrawState() const;

		struct
		{
			uint8_t* host_rdram = nullptr;
			Vulkan::BufferHandle staging_rdram;
			Vulkan::BufferHandle staging_readback;
			std::unique_ptr<std::atomic_uint32_t[]> pending_writes_for_page;
			std::vector<uint32_t> page_to_direct_copy;
			std::vector<uint32_t> page_to_masked_copy;
			std::vector<uint32_t> page_to_pending_readback;
			unsigned num_pages = 0;
			unsigned staging_readback_pages = 0;
			unsigned staging_readback_index = 0; // Ringbuffer the readbacks.
		} incoherent;

		size_t rdram_offset = 0;
		size_t rdram_size = 0;
		bool is_host_coherent = false;
		Vulkan::Buffer* hidden_rdram = nullptr;
		Vulkan::Buffer* tmem = nullptr;
		const ShaderBank* shader_bank = nullptr;

		bool InitCaps();
		void InitBlenderLut();
		void InitBuffers(const RendererOptions& options);
		bool InitInternalUpscalingFactor(const RendererOptions& options);

		struct
		{
			uint32_t addr = 0;
			uint32_t depth_addr = 0;
			uint32_t width = 0;
			uint32_t deduced_height = 0;
			FBFormat fmt = FBFormat::I8;
			bool depth_write_pending = false;
			bool color_write_pending = false;
		} fb;

		struct StreamCaches
		{
			ScissorState scissor_state = {};
			StaticRasterizationState static_raster_state = {};
			DepthBlendState depth_blend_state = {};

			StateCache<StaticRasterizationState, Limits::MaxStaticRasterizationStates> static_raster_state_cache;
			StateCache<DepthBlendState, Limits::MaxDepthBlendStates> depth_blend_state_cache;
			StateCache<TileInfo, Limits::MaxTileInfoStates> tile_info_state_cache;

			StreamCache<TriangleSetup, Limits::MaxPrimitives> triangle_setup;
			StreamCache<ScissorState, Limits::MaxPrimitives> scissor_setup;
			StreamCache<AttributeSetup, Limits::MaxPrimitives> attribute_setup;
			StreamCache<DerivedSetup, Limits::MaxPrimitives> derived_setup;
			StreamCache<InstanceIndices, Limits::MaxPrimitives> state_indices;
			StreamCache<SpanInfoOffsets, Limits::MaxPrimitives> span_info_offsets;
			StreamCache<SpanInterpolationJob, Limits::MaxSpanSetups> span_info_jobs;

			std::vector<UploadInfo> tmem_upload_infos;
			unsigned max_shaded_tiles = 0;
			Vulkan::CommandBufferHandle cmd;
		} stream;

		void EnsureCommandBuffer();

		TileInfo tiles[Limits::MaxNumTiles];
		Vulkan::BufferHandle tmem_instances;
		Vulkan::BufferHandle span_setups;
		Vulkan::BufferHandle blender_divider_lut_buffer;
		Vulkan::BufferViewHandle blender_divider_buffer;

		Vulkan::BufferHandle tile_binning_buffer;
		Vulkan::BufferHandle tile_binning_buffer_coarse;

		Vulkan::BufferHandle indirect_dispatch_buffer;
		Vulkan::BufferHandle tile_work_list;
		Vulkan::BufferHandle per_tile_offsets;
		Vulkan::BufferHandle per_tile_shaded_color;
		Vulkan::BufferHandle per_tile_shaded_depth;
		Vulkan::BufferHandle per_tile_shaded_shaded_alpha;
		Vulkan::BufferHandle per_tile_shaded_coverage;

		struct MappedBuffer
		{
			Vulkan::BufferHandle buffer;
			bool is_host = false;
		};

		struct RenderBuffers
		{
			void init(Vulkan::Device& device, Vulkan::BufferDomain domain, RenderBuffers* borrow);
			static MappedBuffer create_buffer(Vulkan::Device& device, Vulkan::BufferDomain domain, VkDeviceSize size, MappedBuffer* borrow);

			MappedBuffer triangle_setup;
			MappedBuffer attribute_setup;
			MappedBuffer derived_setup;
			MappedBuffer scissor_setup;

			MappedBuffer static_raster_state;
			MappedBuffer depth_blend_state;
			MappedBuffer tile_info_state;

			MappedBuffer state_indices;
			MappedBuffer span_info_offsets;

			MappedBuffer span_info_jobs;
			Vulkan::BufferViewHandle span_info_jobs_view;
		};

		struct RenderBuffersUpdater
		{
			void init(Vulkan::Device& device);
			void upload(Vulkan::Device& device, const StreamCaches& caches, Vulkan::CommandBuffer& cmd);

			template<typename Cache>
			void upload(Vulkan::CommandBuffer& cmd, Vulkan::Device& device,
				const MappedBuffer& gpu, const MappedBuffer& cpu, const Cache& cache, bool& did_upload);

			RenderBuffers cpu, gpu;
		};

		struct InternalSynchronization
		{
			Vulkan::Fence fence;
		};

		struct Constants
		{
			uint32_t blend_color = 0;
			uint32_t fog_color = 0;
			uint32_t env_color = 0;
			uint32_t primitive_color = 0;
			uint32_t fill_color = 0;
			uint8_t min_level = 0;
			uint8_t prim_lod_frac = 0;
			int32_t prim_depth = 0;
			uint16_t prim_dz = 0;
			uint16_t convert[6] = {};

			uint16_t key_width[3] = {};
			uint8_t key_center[3] = {};
			uint8_t key_scale[3] = {};

			bool use_prim_depth = false;
		} constants;

		RenderBuffersUpdater buffer_instances[Limits::NumSyncStates];
		InternalSynchronization internal_sync[Limits::NumSyncStates];
		uint32_t sync_indices_needs_flush = 0;
		unsigned buffer_instance = 0;
		uint32_t base_primitive_index = 0;
		unsigned pending_render_passes = 0;
		unsigned pending_render_passes_upscaled = 0;
		unsigned pending_primitives = 0;
		unsigned pending_primitives_upscaled = 0;

		bool TmemUploadNeedsFlush(uint32_t addr) const;

		bool RenderPassIsUpscaled() const;
		bool ShouldRenderUpscaled() const;

		void FlushQueues();
		void SubmitRenderPass(Vulkan::CommandBuffer& cmd);
		void SubmitRenderPassUpscaled(Vulkan::CommandBuffer& cmd);
		void SubmitRenderPassEnd(Vulkan::CommandBuffer& cmd);
		void SubmitToQueue();
		void begin_new_context();
		void reset_context();
		bool NeedFlush() const;
		void MaintainQueues();
		void MaintainQueuesIdle();
		void UpdateTmemInstances(Vulkan::CommandBuffer& cmd);
		void SubmitSpanSetupJobs(Vulkan::CommandBuffer& cmd, bool upscaled);
		void UpdateDeducedHeight(const TriangleSetup& setup);
		void SubmitTileBinningCombined(Vulkan::CommandBuffer& cmd, bool upscaled);
		void clear_indirect_buffer(Vulkan::CommandBuffer& cmd);
		void SubmitRasterization(Vulkan::CommandBuffer& cmd, Vulkan::Buffer& tmem, bool upscaled);
		void SubmitDepthBlend(Vulkan::CommandBuffer& cmd, Vulkan::Buffer& tmem, bool upscaled, bool force_write_mask);

		enum class ResolveStage
		{
			Pre,
			Post,
			SSAAResolve
		};
		void SubmitUpdateUpscaledDomain(Vulkan::CommandBuffer& cmd, ResolveStage stage);
		void SubmitUpdateUpscaledDomain(Vulkan::CommandBuffer& cmd, ResolveStage stage,
			unsigned addr, unsigned depth_addr,
			unsigned width, unsigned height,
			unsigned pixel_size_log2);
		void SubmitClearSuperSampleWriteMask(Vulkan::CommandBuffer& cmd, unsigned width, unsigned height);

		SpanInfoOffsets AllocateSpanJobs(const TriangleSetup& setup);

		DerivedSetup BuildDerivedAttributes(const AttributeSetup& attr) const;
		void BuildCombinerConstants(DerivedSetup& setup, unsigned cycle) const;
		int filter_debug_channel_x = -1;
		int filter_debug_channel_y = -1;
		bool debug_channel = false;

		void message(const std::string& tag, uint32_t code,
			uint32_t x, uint32_t y, uint32_t z,
			uint32_t num_words, const Vulkan::DebugChannelInterface::Word* words) override;

		bool CanSupportMinimumSubgroupSize(unsigned size) const;
		bool supports_subgroup_size_control(uint32_t minimum_size, uint32_t maximum_size) const;

		std::unordered_set<Util::Hash> pending_async_pipelines;

		unsigned ComputeConservativeMaxNumTiles(const TriangleSetup& setup) const;

		void DeduceStaticTextureState(unsigned tile, unsigned max_lod_level);
		void DeduceNoiseState();
		static StaticRasterizationState NormalizeStaticState(StaticRasterizationState state);
		void FixupTriangleSetup(TriangleSetup& setup) const;

		struct Caps
		{
			int timestamp = 0;
			bool force_sync = false;
			bool ubershader = false;
			bool supports_small_integer_arithmetic = false;
			bool subgroup_tile_binning = false;
			bool subgroup_depth_blend = false;
			bool super_sample_readback = false;
			bool super_sample_readback_dither = false;
			unsigned upscaling = 1;
			unsigned max_num_tile_instances = Limits::MaxTileInstances;
			unsigned max_tiles_x = ImplementationConstants::MaxTilesX;
			unsigned max_tiles_y = ImplementationConstants::MaxTilesY;
			unsigned max_width = Limits::MaxWidth;
			unsigned max_height = Limits::MaxHeight;
		} caps;

		struct PipelineExecutor
		{
			Vulkan::Device* device;
			bool is_sentinel(const Vulkan::DeferredPipelineCompile& compile) const;
			void perform_work(const Vulkan::DeferredPipelineCompile& compile) const;
			void notify_work_locked(const Vulkan::DeferredPipelineCompile& compile) const;
		};

		std::unique_ptr<WorkerThread<Vulkan::DeferredPipelineCompile, PipelineExecutor>> pipeline_worker;

		void ResolveCoherencyHostToGpu(Vulkan::CommandBuffer& cmd);
		void ResolveCoherencyGpuToHost(CoherencyOperation& op, Vulkan::CommandBuffer& cmd);
		uint32_t GetByteSizeForBoundColorFramebuffer() const;
		uint32_t GetByteSizeForBoundDepthFramebuffer() const;
		void MarkPagesForGpuRead(uint32_t base_addr, uint32_t byte_count);
		void LockPagesForGpuWrite(uint32_t base_addr, uint32_t byte_count);

		std::atomic_uint32_t active_submissions;
		void EnqueueFenceWait(Vulkan::Fence fence);
		uint64_t last_submit_ns = 0;

		std::mutex idle_lock;
	};
}
