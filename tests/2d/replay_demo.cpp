#include "replay2d.h"
#include "image_export2d.h"
#include <filesystem>
#include <fstream>
#include <iostream>
int main(int argc,char** argv) try {
    using namespace black::two_d;
    if(argc!=3){std::cerr<<"Usage: black_2d_replay trace.txt output.ppm (use - for built-in trace)\n";return 2;}
    InputTrace2D trace;
    if(std::string(argv[1])=="-") trace=winning_trace_2d();
    else {
        const std::filesystem::path input_path(argv[1]), output_path(argv[2]);
        std::ifstream in(input_path,std::ios::binary);
        if(!in) throw std::runtime_error("cannot open trace");
        if(std::filesystem::exists(output_path) && std::filesystem::equivalent(input_path,output_path))
            throw std::runtime_error("trace and PPM output refer to the same file");
        trace=decode_trace_2d(in);
    }
    ReferenceGame2D game;replay_trace_2d(game,trace);
    std::ofstream out(argv[2],std::ios::binary);
    if(!out) throw std::runtime_error("cannot open PPM output");
    write_ppm_2d(out,game.render());
    // Closing flushes the last buffered bytes; check before reporting success.
    out.close();
    if(!out) throw std::runtime_error("PPM export failed while closing output");
    std::cout<<"Ticks="<<game.ticks()<<" won="<<game.won()<<"\n";
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
