// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#include "N64Graphics.h"
#include "../N64Bus.h"
#include "../N64Video.h"
#include "N64CommandProcessor.h"
#include "N64FrameInterpolator.h"
#include <thread_id.hpp>

using namespace N64Gpu;

struct N64Graphics::Backend final : ValidationInterface
{
	struct ReadbackJob
	{
		VIScanoutBuffer* frame = nullptr;
		uint32_t origin = 0;
	};

	struct ReadbackExecutor
	{
		Vulkan::Device& device;
		N64Video& output;
		N64FrameInterpolator& interpolator;
		uint64_t& completed;

		bool is_sentinel(const ReadbackJob& job) const { return !job.frame; }

		void perform_work(const ReadbackJob& job)
		{
			auto* frame = job.frame;
			const uint8_t* rgba = nullptr;
			if(frame->fence) {
				frame->fence->wait();
				if(frame->buffer && frame->width && frame->height) {
					rgba = static_cast<const uint8_t*>(device.map_host_buffer(*frame->buffer, Vulkan::MEMORY_ACCESS_READ_BIT));
				}
			}
			output.UpdateRgba(rgba, frame->width, frame->height);
			if(rgba) {
				device.unmap_host_buffer(*frame->buffer, Vulkan::MEMORY_ACCESS_READ_BIT);
				interpolator.Process(output, job.origin);
			} else {
				interpolator.Reset();
			}
		}

		void notify_work_locked(const ReadbackJob&) { completed++; }
	};

	Vulkan::Context context;
	Vulkan::Device device;
	std::atomic<bool> failed { false };
	std::unique_ptr<N64CommandProcessor> processor;
	uint32_t scale = 1;
	std::array<VIScanoutBuffer, 2> scanouts;
	uint64_t submitted = 0, completed = 0;
	bool pending = false;
	N64Video backBuffer;
	N64FrameInterpolator interpolator;
	// Destroy the worker first so it drains queued reads before the buffers and device go away.
	WorkerThread<ReadbackJob, ReadbackExecutor> reader { ReadbackExecutor { device, backBuffer, interpolator, completed } };

	void report_rdp_crash(ValidationError, const char*) override { failed = true; }

	void WaitForReadback(uint64_t target)
	{
		reader.wait([this, target]() { return completed >= target; });
	}
};

N64Graphics::N64Graphics(N64Bus& bus, N64Processors& processors) : _bus(bus), _processors(processors)
{
}
N64Graphics::~N64Graphics() = default;

bool N64Graphics::InitializeGpu(uint32_t scale)
{
	CommandProcessorFlags flags = 0;
	switch(scale) {
		case 1: break;
		case 2: flags = COMMAND_PROCESSOR_FLAG_UPSCALING_2X_BIT; break;
		case 4: flags = COMMAND_PROCESSOR_FLAG_UPSCALING_4X_BIT; break;
		case 8: flags = COMMAND_PROCESSOR_FLAG_UPSCALING_8X_BIT; break;
		default: return false;
	}
	Util::register_thread_index(0);
	if(!Vulkan::Context::init_loader(nullptr)) {
		return false;
	}
	auto gpu = std::make_unique<Backend>();
	if(!gpu->context.init_instance_and_device(nullptr, 0, nullptr, 0, 0)) {
		return false;
	}
	gpu->device.set_context(gpu->context);
	gpu->device.init_frame_contexts(3);
	auto size = _bus.Ram.GetSize();
	const auto& limits = gpu->device.get_gpu_properties().limits;
	if(scale > 1 && (uint64_t(size) * scale * scale > limits.maxStorageBufferRange || N64Video::Width * scale > limits.maxImageDimension2D)) {
		return false;
	}
	gpu->processor = std::make_unique<N64CommandProcessor>(gpu->device, _bus.Ram.GetData(), 0, size, size / 2, flags);
	if(!gpu->processor->DeviceIsSupported()) {
		return false;
	}
	gpu->processor->SetValidationInterface(gpu.get());
	gpu->scale = scale;
	_gpu = std::move(gpu);
	return true;
}

void N64Graphics::ResetGpu()
{
	if(!_gpu) {
		return;
	}
	_gpu->processor->idle();
	_gpu->WaitForReadback(_gpu->submitted);
	_gpu->interpolator.Reset();
	_gpu->scanouts = {};
	_gpu->backBuffer.Configure(_pal, _gpu->scale);
	_gpu->pending = true;
	_gpu->failed = false;
	_gpu->processor->ResetScanout();
}

void N64Graphics::Submit(uint32_t opcode)
{
	if(!_gpu || opcode < 8) {
		return;
	}
	_gpu->processor->EnqueueCommand(_words, _packet.data());
	_command.crashed = _gpu->failed;
}

void N64Graphics::SetRegister(uint32_t index, uint32_t data)
{
	if(_gpu && index < static_cast<uint32_t>(VIRegister::Count)) {
		_gpu->processor->SetViRegister(static_cast<VIRegister>(index), data);
	}
}

void N64Graphics::Scanout()
{
	_gpu->processor->SetViRegister(VIRegister::VCurrentLine, _field);
	ScanoutOptions options;
	options.vi.aa = ViOptions.AntiAliasing;
	options.vi.scale = ViOptions.Bilinear;
	options.vi.divot_filter = ViOptions.Divot;
	options.vi.dither_filter = ViOptions.DitherFilter;
	options.downscale_steps = 0;
	options.persist_frame_on_invalid_input = true;
	options.blend_previous_frame = false;
	options.upscale_deinterlacing = true;

	// RI initialization can cross multiple fields in a single CPU step. Never
	// overwrite a staging buffer while the reader is still using it.
	auto& slots = _gpu->scanouts;
	if(_gpu->submitted >= slots.size()) {
		_gpu->WaitForReadback(_gpu->submitted - slots.size() + 1);
	}
	auto& slot = slots[_gpu->submitted % slots.size()];
	_gpu->processor->ScanoutAsyncBuffer(slot, options);
	_gpu->submitted++;
	_gpu->pending = true;
	// Snapshot the VI origin here. The worker must never read live VI registers.
	bool progressive = (_vi[0] & VI_CONTROL_TYPE_RGBA5551_BIT) && !(_vi[0] & VI_CONTROL_SERRATE_BIT);
	_gpu->reader.push({ &slot, ViOptions.FrameInterpolation && progressive ? _vi[1] : 0 });
	_gpu->processor->begin_frame_context();
}

void N64Graphics::Readback(N64Video& video)
{
	if(!_gpu->pending) {
		return;
	}
	_gpu->WaitForReadback(_gpu->submitted);
	if(video.Pixels.size() != _gpu->backBuffer.Pixels.size()) {
		video.Configure(_pal, _gpu->scale);
	}
	video.Pixels.swap(_gpu->backBuffer.Pixels);
	_gpu->pending = false;
}
