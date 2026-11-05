#ifndef CLO3D_GPU_BUFFER_POOL_H
#define CLO3D_GPU_BUFFER_POOL_H

#include <vector>
#include <cstddef>
#include <string>

namespace clo3d {
namespace digital_twin {

/**
 * High-performance GPU Buffer Pool allocation interface.
 */
class GPUBufferPool {
public:
    struct BufferAllocation {
        unsigned int handle = 0;
        size_t size_bytes = 0;
        std::string name;
        bool is_mapped = false;
    };

    GPUBufferPool() : total_allocated_bytes_(0) {}

    BufferAllocation allocate(size_t size_bytes, const std::string& name) {
        BufferAllocation alloc;
        alloc.handle = static_cast<unsigned int>(allocations_.size() + 1);
        alloc.size_bytes = size_bytes;
        alloc.name = name;
        allocations_.push_back(alloc);
        total_allocated_bytes_ += size_bytes;
        return alloc;
    }

    void free(unsigned int handle) {
        for (auto it = allocations_.begin(); it != allocations_.end(); ++it) {
            if (it->handle == handle) {
                total_allocated_bytes_ -= it->size_bytes;
                allocations_.erase(it);
                break;
            }
        }
    }

    size_t get_total_allocated_bytes() const { return total_allocated_bytes_; }
    size_t get_allocation_count() const { return allocations_.size(); }

private:
    std::vector<BufferAllocation> allocations_;
    size_t total_allocated_bytes_;
};

} // namespace digital_twin
} // namespace clo3d

#endif // CLO3D_GPU_BUFFER_POOL_H
