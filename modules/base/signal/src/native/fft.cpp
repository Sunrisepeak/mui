// mlibs.signal's transforms: pocketfft's (mwrap), double precision, one thread.
module mlibs.signal;

import std;
import mcpplibs.mwrap.pocketfft;

namespace mlibs::signal {

void rfft(std::span<const double> values, std::span<std::complex<double>> bins) {
    if (values.empty() || bins.size() < values.size() / 2 + 1)
        return;
    pocketfft::r2c(pocketfft::shape_t{values.size()},
                   pocketfft::stride_t{static_cast<std::ptrdiff_t>(sizeof(double))},
                   pocketfft::stride_t{static_cast<std::ptrdiff_t>(sizeof(std::complex<double>))},
                   std::size_t{0}, pocketfft::FORWARD, values.data(), bins.data(), 1.0);
}

std::vector<std::complex<double>> rfft(std::span<const double> values) {
    std::vector<std::complex<double>> bins(values.empty() ? 0 : values.size() / 2 + 1);
    rfft(values, bins);
    return bins;
}

void irfft(std::span<const std::complex<double>> bins, std::span<double> values) {
    if (values.empty() || bins.size() < values.size() / 2 + 1)
        return;
    pocketfft::c2r(pocketfft::shape_t{values.size()},
                   pocketfft::stride_t{static_cast<std::ptrdiff_t>(sizeof(std::complex<double>))},
                   pocketfft::stride_t{static_cast<std::ptrdiff_t>(sizeof(double))},
                   std::size_t{0}, pocketfft::BACKWARD, bins.data(), values.data(),
                   1.0 / static_cast<double>(values.size()));
}

void fft(std::span<std::complex<double>> values, bool inverse) {
    if (values.empty())
        return;
    const pocketfft::stride_t stride{static_cast<std::ptrdiff_t>(sizeof(std::complex<double>))};
    pocketfft::c2c(pocketfft::shape_t{values.size()}, stride, stride, pocketfft::shape_t{0},
                   inverse ? pocketfft::BACKWARD : pocketfft::FORWARD, values.data(), values.data(),
                   inverse ? 1.0 / static_cast<double>(values.size()) : 1.0);
}

}  // namespace mlibs::signal
