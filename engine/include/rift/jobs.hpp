// SPDX-License-Identifier: MIT
#pragma once
#include "core.hpp"
#include <atomic>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <functional>

namespace rift {
// One producer (the game loop), bounded fan-out, no worker calls into XR
// or the immediate graphics context. Results commit in caller index order.
class Jobs {
    std::mutex mutex;
    std::condition_variable work,done;
    std::thread threads[2];
    std::function<void(size_t)> task;
    std::exception_ptr error;
    int epoch=0,busy=0;
    size_t count=0;
    bool stop=false;
    void worker(int id){
        int last=0;
        for(;;){
            std::unique_lock guard(mutex);
            work.wait(guard,[&]{return stop||epoch!=last;});
            if(stop)return;
            last=epoch;
            const size_t n=count;
            guard.unlock();
            try{
                for(size_t i=id;i<n;i+=2){task(i);++completed[id];}
            }catch(...){
                guard.lock();error=std::current_exception();guard.unlock();
            }
            guard.lock();
            if(!--busy)done.notify_one();
        }
    }
public:
    std::atomic<size_t> completed[2]{};
    bool enabled=true;
    Jobs(){
        threads[0]=std::thread([this]{worker(0);});
        try{threads[1]=std::thread([this]{worker(1);});}
        catch(...){shutdown();throw;}
    }
    void shutdown(){
        {std::lock_guard guard(mutex);stop=true;}
        work.notify_all();
        for(auto& t:threads)if(t.joinable())t.join();
    }
    ~Jobs(){shutdown();}
    template<class Fn>void run(size_t n,Fn&& fn){
        if(!n)return;
        if(!enabled){for(size_t i=0;i<n;i++)fn(i);return;}
        std::unique_lock guard(mutex);
        if(busy)throw std::logic_error("Nested engine job batch");
        task=std::forward<Fn>(fn);count=n;busy=2;error=nullptr;++epoch;
        work.notify_all();
        done.wait(guard,[this]{return !busy;});
        task={};if(error)std::rethrow_exception(error);
    }
};
inline Jobs& jobs(){static Jobs pool;return pool;}
}
