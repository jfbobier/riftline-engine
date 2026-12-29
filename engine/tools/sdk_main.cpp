// SPDX-License-Identifier: MIT
#include "sdk/sdk.hpp"
#include <iostream>
using namespace rift::sdk;
int wmain(int argc,wchar_t** argv){
    try{
        std::vector<std::wstring> args(argv+1,argv+argc);
        if(!args.empty()&&args[0]==L"sdk")args.erase(args.begin());
        if(!args.empty()&&args[0]==L"generate"){
            exportSdk(args.size()>1?args[1]:L"engine/Agent");
            std::cout<<"{\"ok\":true}\n";return 0;
        }
        Config config;
        config.args=args;
        for(auto& a:args){
            if(a.starts_with(L"--config="))config.user=a.substr(9);
            if(a.starts_with(L"--live="))config.live=a.substr(7);
        }
        auto settings=config.read();settings.resolve({});
        std::cout<<describe(args,settings)<<'\n';
        return 0;
    }catch(const std::exception& e){std::cout<<diagnostic("sdk",e.what())<<'\n';return 2;}
}
