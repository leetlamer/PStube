#pragma once
#include "../../src/shared/core.h"
#include <condition_variable>
#include <deque>
#include <mutex>

namespace pstube_native {
// One task per card in the current bounded thumbnail job. Closing drains the
// queue on normal completion and wakes the consumer on navigation cancellation.
class CardRatingsQueue {
public:
    struct Task {smarttube::Video video;bool hasDetails=false;};
    void push(Task task){
        {
            std::lock_guard<std::mutex> lock(mutex);
            if(closed)return;
            pending.push_back(std::move(task));
        }
        changed.notify_one();
    }
    bool take(Task& task){
        std::unique_lock<std::mutex> lock(mutex);
        changed.wait(lock,[&]{return closed || !pending.empty();});
        if(pending.empty())return false;
        task=std::move(pending.front());pending.pop_front();return true;
    }
    void close(){
        {std::lock_guard<std::mutex> lock(mutex);closed=true;}
        changed.notify_all();
    }
private:
    std::mutex mutex;
    std::condition_variable changed;
    std::deque<Task> pending;
    bool closed=false;
};
}
