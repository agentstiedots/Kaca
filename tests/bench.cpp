#include "Editor.hpp"
#include <chrono>
#include <iostream>

using namespace snap;
using Clock=std::chrono::steady_clock;

int main(){
    // Median of identical gestures. Excludes screen capture, UI drawing and PNG encoding.
    for(int samples:{30,600}){
        std::vector<double> times[4];
        for(int run=0;run<=11;++run){
            Editor e(Image(3840,2160),2);
            e.screen.opaque();
            e.key('a');e.key('m');
            auto start=Clock::now();
            e.down({55,600});
            auto down=Clock::now();
            for(int i=0;i<samples;++i) e.motion({55+i*6,600+int(440*std::sin(i*.04))});
            auto moved=Clock::now();
            e.up(e.pointer);
            auto finished=Clock::now();
            if(!e.prepareCopy() || !e.report.valid || !e.report.tiles) return 1;
            auto copied=Clock::now();
            if(!run) continue;
            auto ms=[](auto a,auto b){return std::chrono::duration<double,std::milli>(b-a).count();};
            times[0].push_back(ms(down,moved));
            times[1].push_back(ms(moved,finished));
            times[2].push_back(ms(finished,copied));
            times[3].push_back(ms(start,copied));
        }
        std::cout<<"4K "<<samples<<" samples (ms), move / finish / verify / total:";
        for(auto &t:times){
            std::sort(t.begin(),t.end());
            std::cout<<" "<<t[t.size()/2];
        }
        std::cout<<"\n";
    }
}
