#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <atomic>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
namespace process_pool {
using std::size_t;
using std::uint64_t;
using std::atomic;
using std::string;
class ShmPool{
public:
    struct Block{ uint64_t offset; uint32_t size; uint32_t flags; };
    ShmPool() : base_(nullptr), total_size_(0), free_offset_(0), fd_(-1), name_(){
    }
    ~ShmPool(){ destroy(); }
    ShmPool(const ShmPool&) = delete;
    ShmPool& operator=(const ShmPool&) = delete;
    bool create(const string& nm, size_t sz){
        name_ = nm;
        total_size_ = sz;
        fd_ = shm_open(name_.c_str(), O_CREAT | O_RDWR | O_EXCL, 0600);
        if(fd_ < 0){
            fd_ = shm_open(name_.c_str(), O_RDWR, 0600);
            if(fd_ < 0) return false;
        }
        else{
            if(ftruncate(fd_, total_size_) < 0){
                close(fd_);
                fd_ = -1;
                return false;
            }
        }
        base_ = (char*)mmap(nullptr, total_size_, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0);
        if(base_ == MAP_FAILED){
            close(fd_);
            fd_ = -1;
            base_ = nullptr;
            return false;
        }
        free_offset_.store(0, std::memory_order_release);
        return true;
    }
    bool open(const string& nm, size_t sz){
        name_ = nm;
        total_size_ = sz;
        fd_ = shm_open(name_.c_str(), O_RDWR, 0600);
        if(fd_ < 0) return false;
        base_ = (char*)mmap(nullptr, total_size_, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0);
        if(base_ == MAP_FAILED){
            close(fd_);
            fd_ = -1;
            base_ = nullptr;
            return false;
        }
        return true;
    }
    Block allocate(uint32_t sz){
        Block b;
        uint64_t off = free_offset_.fetch_add(sz, std::memory_order_relaxed);
        if(off + sz > total_size_){
            b.offset = UINT64_MAX;
            b.size = 0;
            return b;
        }
        b.offset = off;
        b.size = sz;
        b.flags = 0;
        return b;
    }
    void* ptr(const Block& b){
        if(b.offset == UINT64_MAX || !base_) return nullptr;
        return base_ + b.offset;
    }
    const void* ptr(const Block& b) const{
        if(b.offset == UINT64_MAX || !base_) return nullptr;
        return base_ + b.offset;
    }
    void destroy(){
        if(base_ && base_ != MAP_FAILED){ munmap(base_, total_size_); base_ = nullptr; }
        if(fd_ >= 0){ close(fd_); fd_ = -1; }
        if(!name_.empty()) shm_unlink(name_.c_str());
    }
    char* base(){ return base_; }
    size_t size() const{ return total_size_; }
private:
    char* base_;
    size_t total_size_;
    atomic<uint64_t> free_offset_;
    int fd_;
    string name_;
};
}
