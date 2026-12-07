#include "../experimental/native-decoder/thumbnail_mailbox.h"
#include "../experimental/native-decoder/native_jpeg.h"
#include <algorithm>
#include <atomic>
#include <cassert>
#include <fstream>
#include <iterator>
#include <thread>

int main(int argc,char** argv){
    assert(argc==2);
    std::ifstream input(argv[1],std::ios::binary);
    std::vector<char> jpeg((std::istreambuf_iterator<char>(input)),{});
    auto reference=pstube_native::decodeNativeJpeg(jpeg.data(),jpeg.size());
    assert(reference);
    pstube_native::ThumbnailMailbox mailbox;
    std::thread producer([&]{
        auto storage=std::make_shared<std::vector<uint32_t>>(480*270);
        pstube_native::ThumbnailPacket packet;
        packet.image=pstube_native::decodeNativeJpeg(jpeg.data(),jpeg.size(),nullptr,storage->data(),storage->size(),storage);
        assert(packet.image && mailbox.publish(std::move(packet)));
    });
    producer.join();
    pstube_native::ThumbnailPacket result;
    assert(mailbox.take(result) && result.image && result.image->pixelCount()==reference->pixelCount());
    assert(std::equal(reference->data(),reference->data()+reference->pixelCount(),result.image->data()));
    assert(mailbox.publish(std::move(result)));
    std::atomic<bool> entered{false};
    std::thread pending([&]{
        pstube_native::ThumbnailPacket next;
        entered=true;
        assert(!mailbox.publish(std::move(next)));
    });
    while(!entered)std::this_thread::yield();
    mailbox.close();
    pending.join();
    puts("PASS: background JPEG handoff, identical pixels, storage lifetime and cancellation");
}
