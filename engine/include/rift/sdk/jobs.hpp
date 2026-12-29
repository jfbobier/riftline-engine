// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <utility>
#include <vector>
#include <atomic>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <functional>
#include <deque>
#include <future>
namespace rift {
// Fork/join graph. A group is a dependency fence. Never leave the scope that
// owns the task inputs before draining it, even when a sibling task fails.
class Jobs {
    static constexpr unsigned limit=6;
    struct Lane {
        std::thread thread;
        std::mutex mutex;
        std::condition_variable wake;
        std::deque<std::packaged_task<void()>> tasks;
        bool quit=false;
    } lanes[limit];
    inline static thread_local bool worker=false;
    unsigned count=0,cursor=0;
    void pump(unsigned i){
        worker=true;
        auto& q=lanes[i];
        for(;;){
            std::unique_lock lock(q.mutex);
            q.wake.wait(lock,[&]{return q.quit||!q.tasks.empty();});
            if(q.tasks.empty())return;
            auto fn=std::move(q.tasks.front());q.tasks.pop_front();
            lock.unlock();++completed[i];fn();
        }
    }
public:
    std::atomic<size_t> completed[limit]{};
    bool enabled=true;
    Jobs(){
        unsigned n=std::clamp(std::thread::hardware_concurrency()/2,2u,limit);
        try{for(;count<n;++count)lanes[count].thread=std::thread([this,i=count]{pump(i);});}
        catch(...){shutdown();throw;}
    }
    ~Jobs(){shutdown();}
    void shutdown(){
        for(auto& q:lanes)if(q.thread.joinable()){
            {std::lock_guard lock(q.mutex);q.quit=true;}
            q.wake.notify_one();q.thread.join();
        }
    }
    unsigned width()const{return enabled?count:0;}
    struct Group {
        std::vector<std::future<void>> pending;
        ~Group(){for(auto& f:pending)if(f.valid())f.wait();}
        void join(){
            std::exception_ptr failure;
            for(auto& f:pending)try{f.get();}catch(...){if(!failure)failure=std::current_exception();}
            pending.clear();
            if(failure)std::rethrow_exception(failure);
        }
    };
    // Only the simulation/render thread enqueues work. Nested forks execute
    // in place, avoiding worker-on-worker waits or a second thread pool.
    template<class F>void fork(Group& group,F&& fn){
        if(worker||!enabled){fn();return;}
        auto& q=lanes[(cursor++)%count];
        std::packaged_task<void()> t(std::forward<F>(fn));
        group.pending.emplace_back(t.get_future());
        try{
            std::lock_guard lock(q.mutex);
            q.tasks.emplace_back(std::move(t));
        }catch(...){group.pending.pop_back();throw;}
        q.wake.notify_one();
    }
    template<class F>void run(size_t n,F&& fn){
        if(!enabled||worker||n<5){for(size_t i=0;i<n;i++)fn(i);return;}
        Group group;
        const size_t chunks=std::min<size_t>(count,(n+2)/3);
        for(size_t i=0;i<chunks;i++)fork(group,[&,i,chunks]{
            for(size_t j=i;j<n;j+=chunks)fn(j);
        });
        group.join();
    }
};
inline Jobs& jobs(){static Jobs pool;return pool;}
}
