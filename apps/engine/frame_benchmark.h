#pragma once
#include <algorithm>
#include <cmath>
#include <chrono>
#include <iostream>
#include <iomanip>
#include <vector>
#include <string_view>

namespace frame_benchmark {
using Clock = std::chrono::steady_clock;
inline double Ms(Clock::time_point a, Clock::time_point b) {
    return std::chrono::duration<double, std::milli>(b-a).count();
}
template<class C> bool ParseCount(std::basic_string_view<C> v, unsigned& result) {
    unsigned n=0;
    if(v.empty()||v.size()>4) return false;
    for(C c:v) {if(c<C('0')||c>C('9'))return false;n=n*10+unsigned(c-C('0'));}
    if(n<100||n>2000)return false;
    result=n;return true;
}
inline void Report(const char* label, std::vector<double> samples) {
    std::sort(samples.begin(),samples.end());
    std::cout<<std::fixed<<std::setprecision(6)<<"TIMING "<<label<<" count="<<samples.size();
    if(!samples.empty()){
        const auto rank=[&](double q){return samples[std::size_t(std::ceil(q*double(samples.size())))-1];};
        std::cout<<" p50_ms="<<rank(.50)<<" p99_ms="<<rank(.99)<<" max_ms="<<samples.back();
    }
    std::cout<<'\n';
}
}
