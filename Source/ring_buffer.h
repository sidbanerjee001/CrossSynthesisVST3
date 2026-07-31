#pragma once

#include <assert.h>
#include <vector>
#include <complex>
#include <iostream>

using ComplexBuffer = std::vector<std::complex<float>>;

// All sizes are inferred from the buffers/params passed in, so callers are
// free to pick their own block size and ring buffer length at runtime
// (buffer.size() must be an exact multiple of incoming_block.size()).
inline void add_block(ComplexBuffer& buffer, int &insertion_idx, const ComplexBuffer& incoming_block, int &numOperations, bool &is_primed) {
    const auto bufferSize = buffer.size();
    const auto blockSize = incoming_block.size();

    assert(blockSize > 0 && bufferSize % blockSize == 0);
    assert(insertion_idx >= 0 && static_cast<size_t>(insertion_idx) < bufferSize);

    for (size_t i = 0; i < blockSize; i++) {
        buffer[static_cast<size_t>(insertion_idx) + i] = incoming_block[i];
    }
    insertion_idx = static_cast<int>((static_cast<size_t>(insertion_idx) + blockSize) % bufferSize);
    numOperations += 1;

    if (static_cast<size_t>(numOperations) >= bufferSize / blockSize) {
        is_primed = true;
    }
}

// Returns the ring's contents in chronological order (oldest sample first).
// head is the insertion index, i.e. the position of the oldest sample.
inline ComplexBuffer unwrap_ring(const ComplexBuffer& ring, int head) {
    const auto size = ring.size();
    ComplexBuffer out(size);
    for (size_t i = 0; i < size; i++) {
        out[i] = ring[(static_cast<size_t>(head) + i) % size];
    }
    return out;
}

inline void print_buffer(const ComplexBuffer& buffer) {
    for (const auto& sample : buffer) {
        std::cout << sample << " ";
    }
    std::cout << "\n";
}

inline void process_buffer(ComplexBuffer& processed_block_buffer, const ComplexBuffer& signal_ring_buffer, const ComplexBuffer& sidechain_ring_buffer, int signal_rb_head) {
    const auto bufferSize = signal_ring_buffer.size();
    // In practice, FFT => Processing => iFFT will live here
    for (size_t i = 0; i < bufferSize; i++) {
        const auto idx = (static_cast<size_t>(signal_rb_head) + i) % bufferSize;
        processed_block_buffer[idx] = signal_ring_buffer[idx] + sidechain_ring_buffer[idx];
    }
}

inline void update_output_accumulator(ComplexBuffer& output_accumulator, const ComplexBuffer& processed_block_buffer) {
    for (size_t i = 0; i < output_accumulator.size(); i++) {
        output_accumulator[i] += processed_block_buffer[i];
    }
}

inline ComplexBuffer return_block(ComplexBuffer& output_accumulator, int &output_accumulator_head, int blockSize) {
    const auto bufferSize = output_accumulator.size();
    ComplexBuffer ret;
    ret.reserve(static_cast<size_t>(blockSize));

    for (int i = 0; i < blockSize; i++) {
        ret.push_back(output_accumulator[(static_cast<size_t>(output_accumulator_head) + i) % bufferSize]);
    }

    // Flush current block
    for (int i = 0; i < blockSize; i++) {
        output_accumulator[(static_cast<size_t>(output_accumulator_head) + i) % bufferSize] = std::complex<float>(0.0f, 0.0f);
    }

    output_accumulator_head = static_cast<int>((static_cast<size_t>(output_accumulator_head) + blockSize) % bufferSize);
    return ret;
}
