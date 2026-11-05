#ifndef CLO3D_GPU_RESOURCE_MANAGER_H
#define CLO3D_GPU_RESOURCE_MANAGER_H

#include "GPUBufferPool.h"

namespace clo3d {
namespace digital_twin {

/**
 * GPU Resource Manager.
 * Monitors allocated bytes, resident bytes, buffer lifetimes, and detects memory leaks.
 */
class GPUResourceManager {
public:
    GPUResourceManager() : resident_bytes_(0) {}

    GPUBufferPool::BufferAllocation allocate_buffer(size_t size, const std::string& name) {
        auto alloc = pool_.allocate(size, name);
        resident_bytes_ += size;
        return alloc;
    }

    void free_buffer(unsigned int handle) {
        pool_.free(handle);
    }

    size_t get_allocated_bytes() const { return pool_.get_total_allocated_bytes(); }
    size_t get_resident_bytes() const { return resident_bytes_; }
    bool check_leaks() const { return pool_.get_allocation_count() != 0; }

private:
    GPUBufferPool pool_;
    size_t resident_bytes_;
};

} // namespace digital_twin
} // namespace clo3d

#endif // CLO3D_GPU_RESOURCE_MANAGER_H
