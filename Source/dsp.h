#pragma once

#include <complex>
#include <vector>
#include <cmath>
#include <numbers>

#define PI_F std::numbers::pi_v<float>

inline unsigned int reverse_bits(unsigned int x, int num_bits) {
    unsigned int ret = 0;
    for (int i = 0; i < num_bits; i++) {
        ret <<= 1;
        unsigned int LSB = x & 1;
        ret |= LSB;
        x >>= 1;
    }
    return ret;
}

inline void reorder_signal(std::vector<std::complex<float>>& signal, int num_bits) {
    unsigned int N = signal.size();
    for (int i = 0; i < N; i++) {
        unsigned int reversed_i = reverse_bits(i, num_bits);
        if (reversed_i > i) {
            std::swap(signal[i], signal[reversed_i]);
        }
    }
}

inline std::vector<std::complex<float>> FFT(const std::vector<std::complex<float>>& signal, int buffer_length, bool inverse) {

    std::vector<std::complex<float>> ret(buffer_length, std::complex<float>(0.0f, 0.0f));
    for (unsigned int i = 0; i < buffer_length; i++) {
        ret[i] = signal[i];
    }

    reorder_signal(ret, static_cast<int>(std::log2(buffer_length)));

    int sign = (inverse) ? 1 : -1;

    int N = buffer_length;
    for (unsigned int size = 2; size <= N; size *= 2) {
        for (unsigned int start = 0; start < N; start += size) {
            unsigned int half = size / 2;
            for (int k = 0; k < half; k++) {
                std::complex<float> W = std::polar(1.0f, sign * k * 2 * PI_F / size);
                std::complex<float> even = ret[start + k];
                std::complex<float> odd = ret[start + k + half];

                ret[start + k] = even + W * odd;
                ret[start + k + half] = even - W * odd;
            }
        }
    }

    if (inverse) {
        for (unsigned int i = 0; i < N; i++) {
            ret[i] /= N;
        }
    }

    return ret;
}

inline std::vector<std::complex<float>> whiten_signal(std::vector<std::complex<float>>& signal_spectrum, int buffer_length) {
    std::vector<std::complex<float>> whitened_signal(buffer_length, std::complex<float>(0.0f, 0.0f));
    for (unsigned int i = 0; i < buffer_length; i++) {
        whitened_signal[i] = signal_spectrum[i] / (std::abs(signal_spectrum[i]) + std::numeric_limits<float>::epsilon());
    }
    return whitened_signal;
}

inline std::vector<std::complex<float>> cepstral_smooth(std::vector<std::complex<float>>& signal_spectrum, int buffer_length, int sample_rate, float cutoff_pitch) {
    std::vector<std::complex<float>> ret(buffer_length, std::complex<float>(0.0f, 0.0f));
    std::vector<std::complex<float>> cepstrum(buffer_length, std::complex<float>(0.0f, 0.0f));
    std::vector<float> signal_spectrum_phases(buffer_length, 0.0f);
    int quefrency_cutoff = static_cast<int>(std::round(sample_rate / cutoff_pitch));

    for (unsigned int i = 0; i < buffer_length; i++) {
        signal_spectrum_phases[i] = std::arg(signal_spectrum[i]);
        ret[i] = std::log(std::abs(signal_spectrum[i]) + std::numeric_limits<float>::epsilon());
        cepstrum[i] = ret[i];
    }
    FFT(cepstrum, buffer_length, true);
    for (unsigned int i = quefrency_cutoff; i < buffer_length; i++) {
        cepstrum[i] = std::complex<float>(0.0f, 0.0f);
    }
    FFT(cepstrum, buffer_length, false);

    for (unsigned int i = 0; i < buffer_length; i++) {
        ret[i] = std::polar(std::exp(cepstrum[i].real()), signal_spectrum_phases[i]);
    }

    return ret;
}

inline std::vector<std::complex<float>> spectral_blend(std::vector<std::complex<float>>& src_spectrum, std::vector<std::complex<float>>& sidechain_spectrum, float alpha, int sample_rate, float cutoff_pitch, int buffer_length) {
    // spectral_mask = alpha * envelope(src_spectrum) + (1-alpha) * envelope(sidechain_spectrum);
    if (alpha < 0 || alpha > 1) {
        return {};
    }

    // whiten source
    std::vector<std::complex<float>> whitened_signal(buffer_length, std::complex<float>(0.0f, 0.0f));
    whitened_signal = whiten_signal(src_spectrum, buffer_length);

    // compute cepstrally smoothed envelopes
    std::vector<std::complex<float>> cepstrally_smoothed_src = cepstral_smooth(src_spectrum, buffer_length, sample_rate, cutoff_pitch);
    std::vector<std::complex<float>> cepstrally_smoothed_sidechain = cepstral_smooth(sidechain_spectrum, buffer_length, sample_rate, cutoff_pitch);

    // create spectral mask
    std::vector<float> spectral_mask(buffer_length, 0.0f);
    for (unsigned int i = 0; i < buffer_length; i++) {
        spectral_mask[i] = alpha * std::abs(cepstrally_smoothed_src[i]) + (1 - alpha) * std::abs(cepstrally_smoothed_sidechain[i]);
    }

    // apply spectral mask to whitened signal
    std::vector<std::complex<float>> ret_signal(buffer_length, std::complex<float>(0.0f, 0.0f));
    for (unsigned int i = 0; i < buffer_length; i++) {
        ret_signal[i] = std::polar(std::abs(whitened_signal[i]) * spectral_mask[i], std::arg(src_spectrum[i]));
    }

    return ret_signal;
}

inline std::vector<std::complex<float>> cross_synthesize(std::vector<std::complex<float>>& src_signal, std::vector<std::complex<float>>& sidechain_signal, int buffer_length, int sample_rate, float cutoff_pitch, float alpha) {
    // Directly modifies the cepstrum of source signal by the sidechain's cepstrum

    if (alpha < 0 || alpha > 1) {
        return {};
    }
    
    std::vector<std::complex<float>> ret(buffer_length, std::complex<float>(0.0f, 0.0f));
    std::vector<std::complex<float>> temp_buffer(buffer_length, std::complex<float>(0.0f, 0.0f));

    std::vector<std::complex<float>> src_cepstrum(buffer_length, std::complex<float>(0.0f, 0.0f));
    std::vector<std::complex<float>> sidechain_cepstrum(buffer_length, std::complex<float>(0.0f, 0.0f));

    std::vector<float> src_signal_phases(buffer_length, 0.0f);
    int quefrency_cutoff = static_cast<int>(std::round(sample_rate / cutoff_pitch));

    std::vector<std::complex<float>>src_spectrum = FFT(src_signal, buffer_length, false);
    std::vector<std::complex<float>>sidechain_spectrum = FFT(sidechain_signal, buffer_length, false);

    for (unsigned int i = 0; i < buffer_length; i++) {
        src_signal_phases[i] = std::arg(src_spectrum[i]);
        ret[i] = std::log(std::abs(src_spectrum[i]) + std::numeric_limits<float>::epsilon());
        src_cepstrum[i] = ret[i];

        temp_buffer[i] = std::log(std::abs(sidechain_spectrum[i]) + std::numeric_limits<float>::epsilon());
        sidechain_cepstrum[i] = temp_buffer[i];
    }
    src_cepstrum = FFT(src_cepstrum, buffer_length, true);
    sidechain_cepstrum = FFT(sidechain_cepstrum, buffer_length, true);

    for (unsigned int i = 0; i < quefrency_cutoff; i++) {
        src_cepstrum[i] = (alpha * sidechain_cepstrum[i]) + ((1-alpha)*src_cepstrum[i]);
    }
    src_spectrum = FFT(src_cepstrum, buffer_length, false);

    for (unsigned int i = 0; i < buffer_length; i++) {
        ret[i] = std::polar(std::exp(src_spectrum[i].real()), src_signal_phases[i]);
    }

    return ret;
}