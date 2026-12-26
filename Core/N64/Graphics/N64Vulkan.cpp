// Adapted from ares v139, copyright (c) 2004-2021 ares team, Near et al.
// ISC license. See Core/N64/LICENSE.ares.
#include "N64Graphics.h"
#include "../N64Bus.h"
#include "../N64Video.h"
#include "N64CommandProcessor.h"
#include <thread_id.hpp>

using namespace N64Gpu;

struct N64Graphics::Backend final : ValidationInterface
{
	Vulkan::Context context;
	Vulkan::Device device;
	std::atomic<bool> failed { false };
	std::unique_ptr<N64CommandProcessor> processor;
	VIScanoutBuffer scanout;
	uint32_t scanoutCount = 0, endCount = 0;

	void report_rdp_crash(ValidationError, const char*) override { failed = true; }

	void FinishScanout()
	{
		if(scanout.fence) {
			scanout.fence->wait();
		}
		endCount = scanoutCount;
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
	_gpu = std::move(gpu);
	return true;
}

void N64Graphics::ResetGpu()
{
	if(!_gpu) {
		return;
	}
	_gpu->processor->idle();
	_gpu->FinishScanout();
	_gpu->scanout = {};
	_gpu->failed = false;
	_gpu->processor->ResetScanout();
}

void N64Graphics::Submit(uint32_t opcode)
{
	if(!_gpu || opcode < 8) {
		return;
	}
	auto& processor = *_gpu->processor;
	processor.EnqueueCommand(_words, _packet.data());
	// FullSync makes the completed writes visible to the CPU before the MI interrupt.
	if(opcode == static_cast<uint32_t>(Op::SyncFull)) {
		processor.WaitForTimeline(processor.SignalTimeline());
	}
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
	// RI initialization can cross several fields in one CPU step. Only the last
	// field has a host consumer. Retire any earlier one here on the same thread.
	_gpu->FinishScanout();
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
	_gpu->processor->ScanoutAsyncBuffer(_gpu->scanout, options);
	_gpu->scanoutCount++;
	_gpu->processor->begin_frame_context();
}

void N64Graphics::Readback(N64Video& video)
{
	auto& frame = _gpu->scanout;
	_gpu->FinishScanout();
	const uint8_t* rgba = nullptr;
	if(frame.fence && frame.buffer && frame.width && frame.height) {
		rgba = static_cast<const uint8_t*>(_gpu->device.map_host_buffer(*frame.buffer, Vulkan::MEMORY_ACCESS_READ_BIT));
	}
	video.UpdateRgba(rgba, frame.width, frame.height);
	if(rgba) {
		_gpu->device.unmap_host_buffer(*frame.buffer, Vulkan::MEMORY_ACCESS_READ_BIT);
	}
}
