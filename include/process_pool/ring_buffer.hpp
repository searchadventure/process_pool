#pragma once
#include <atomic>
#include <cstddef>
#include <cstring>
#include <new>
namespace process_pool {
using std::atomic;
using std::size_t;
template<typename T, size_t N>
class RingBuffer{
    static_assert((N & (N - 1)) == 0, "N must be power of 2");
    static constexpr size_t M = N - 1;
    T slots_[N];
    alignas(64) atomic<size_t> head_{0};
    alignas(64) atomic<size_t> tail_{0};
    char pad_[64];
public:
    RingBuffer(){
        for(size_t i=0; i<N; ++i) new(&slots_[i]) T();
    }
    ~RingBuffer(){
        for(size_t i=0; i<N; ++i) slots_[i].~T();
    }
    RingBuffer(const RingBuffer&) = delete;
    RingBuffer& operator=(const RingBuffer&) = delete;
    bool try_push(const T& item){
        size_t h = head_.load(std::memory_order_relaxed);
        if(h - tail_.load(std::memory_order_acquire) >= N) return false;
        slots_[h & M] = item;
        head_.store(h+1, std::memory_order_release);
        return true;
    }
    bool try_pop(T& item){
        size_t t = tail_.load(std::memory_order_relaxed);
        if(t == head_.load(std::memory_order_acquire)) return false;
        item = slots_[t & M];
        tail_.store(t+1, std::memory_order_release);
        return true;
    }
    size_t size() const{
        return head_.load(std::memory_order_acquire) - tail_.load(std::memory_order_acquire);
    }
    bool empty() const{ return size() == 0; }
    bool full() const{ return size() >= N; }
    size_t capacity() const{ return N; }
};
}
