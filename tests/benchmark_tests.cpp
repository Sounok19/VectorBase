#include "../benchmarks/stats.hpp"
#include <iostream>
int main() {
    using namespace bench;
    if (percentile({100,4,1,2,3},50)!=3 || percentile({9,7,8,10},50)!=8) return 1;
    std::vector<double> times;
    for (int i=220;i>0;--i) times.push_back(i);
    if (percentile(times,95)!=209 || percentile(times,50)!=110) return 2;
    if (shared({{5,1},{9,2}},{{9,1},{9,2}})!=1) return 3;
    if (shared({{1,0},{2,1}},{{2,1},{1,0}})!=2) return 4;
    try { percentile({},95); return 5; } catch (const std::invalid_argument&) {}
    std::cout << "Percentiles and ID overlap passed.\n";
}
