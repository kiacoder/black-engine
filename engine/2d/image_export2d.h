#pragma once
#include "reference_raster2d.h"
#include <filesystem>
#include <fstream>
#include <ostream>
namespace black::two_d {
// P6 PPM RGB export. Alpha is omitted, not composited.
inline void write_ppm_2d(std::ostream& out,const ReferenceImage2D& image) {
    if(!image.valid()) throw std::invalid_argument("invalid reference image");
    out<<"P6\n"<<image.width()<<' '<<image.height()<<"\n255\n";
    for (auto pixel:image.pixels()) {
        const unsigned char rgb[]={static_cast<unsigned char>(pixel),
            static_cast<unsigned char>(pixel>>8),static_cast<unsigned char>(pixel>>16)};
        out.write(reinterpret_cast<const char*>(rgb),3);
    }
    if (!out) throw std::runtime_error("PPM export failed");
}
inline void write_ppm_file_2d(const std::filesystem::path& path,const ReferenceImage2D& image) {
    if(!image.valid()) throw std::invalid_argument("invalid reference image");
    std::ofstream out(path,std::ios::binary);
    if (!out) throw std::runtime_error("cannot open PPM output");
    write_ppm_2d(out,image);
    // Closing flushes the last buffered bytes; check before reporting success.
    out.close();
    if (!out) throw std::runtime_error("PPM export failed while closing output");
}
} // namespace black::two_d
