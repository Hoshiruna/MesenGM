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

#include <algorithm>
#include <chrono>
#include "N64CommandRing.h"
#include "N64CommandProcessor.h"
#include "thread_id.hpp"
#include <assert.h>

namespace N64Gpu
{
	void N64CommandRing::init(
		N64CommandProcessor* processor_, unsigned count)
	{
		assert((count & (count - 1)) == 0);
		TeardownThread();
		processor = processor_;
		ring.resize(count);
		write_count = 0;
		read_count = 0;
		completed_count = 0;
		thr = std::thread(&N64CommandRing::ThreadLoop, this);
	}

	void N64CommandRing::TeardownThread()
	{
		if(thr.joinable()) {
			EnqueueCommand(0, nullptr);
			thr.join();
		}
	}

	N64CommandRing::~N64CommandRing()
	{
		TeardownThread();
	}

	void N64CommandRing::drain()
	{
		std::unique_lock<std::mutex> holder { lock };
		cond.wait(holder, [this]() {
			return write_count == completed_count;
		});
	}

	void N64CommandRing::EnqueueCommand(unsigned num_words, const uint32_t* words)
	{
		std::unique_lock<std::mutex> holder { lock };
		cond.wait(holder, [this, num_words]() {
			return write_count + num_words + 1 <= read_count + ring.size();
		});

		const bool was_empty = write_count == read_count;
		size_t mask = ring.size() - 1;
		ring[write_count++ & mask] = num_words;
		for(unsigned i = 0; i < num_words; i++) {
			ring[write_count++ & mask] = words[i];
		}

		if(was_empty) {
			cond.notify_one();
		}
	}

	void N64CommandRing::ThreadLoop()
	{
		Util::register_thread_index(0);

		std::vector<uint32_t> batch(ring.size());
		const size_t mask = ring.size() - 1;

		for(;;) {
			size_t count;
			{
				std::unique_lock<std::mutex> holder { lock };
				if(!cond.wait_for(holder, std::chrono::microseconds(500), [this]() { return write_count > read_count; })) {
					holder.unlock();
					const uint32_t idle = uint32_t(Op::MetaIdle) << 24;
					processor->EnqueueCommandDirect(1, &idle);
					continue;
				}

				// The producer publishes complete packets under this lock. Copy the
				// pending batch so it can refill the ring while we process it.
				count = size_t(write_count - read_count);
				const size_t start = read_count & mask;
				const size_t first = std::min(count, ring.size() - start);
				std::copy_n(ring.data() + start, first, batch.data());
				std::copy_n(ring.data(), count - first, batch.data() + first);
				read_count = write_count;
				cond.notify_one();
			}

			for(size_t i = 0; i < count;) {
				const uint32_t words = batch[i++];
				if(!words) {
					return;
				}
				processor->EnqueueCommandDirect(words, batch.data() + i);
				i += words;
			}

			std::lock_guard<std::mutex> holder { lock };
			completed_count = read_count;
			cond.notify_one();
		}
	}
}
