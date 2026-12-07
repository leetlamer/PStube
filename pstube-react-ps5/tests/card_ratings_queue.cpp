#include "../experimental/native-decoder/card_ratings_queue.h"
#include "../experimental/native-decoder/navigation_repeat.h"
#include <cassert>
#include <thread>

int main(){
    pstube_native::CardRatingsQueue queue;
    using Task=pstube_native::CardRatingsQueue::Task;
    std::thread consumer([&]{
        Task item;
        for(int i=0;i<32;i++){
            assert(queue.take(item));
            assert(item.video.id==std::to_string(i) && item.hasDetails==(i%2==0));
        }
        assert(!queue.take(item));
    });
    for(int i=0;i<32;i++){
        Task item;item.video.id=std::to_string(i);item.hasDetails=i%2==0;
        queue.push(std::move(item));
    }
    queue.close();queue.push({});consumer.join();
    pstube_native::NavigationRepeat nav;
    assert(nav.update(1,0)==1 && !nav.update(1,449999) && nav.update(1,450000)==1);
    assert(!nav.update(1,569999) && nav.update(1,570000)==1);
    assert(nav.update(1,1500000)==1 && !nav.update(1,1559999) && nav.update(1,1560000)==1);
    assert(nav.update(2,1560001)==2 && !nav.update(2,1560002));
    assert(!nav.update(0,1560003) && nav.update(2,1560004)==2);
}
