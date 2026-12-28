#pragma once

#include "drm_uapi.hpp"

namespace linuxdrm {
    using drm::u32;
    using drm::u64;

    /// Fixed-capacity DRM handle table.  Handles are small non-zero integers
    /// scoped to one open DRM file, matching the GEM handle contract: the
    /// lowest free slot is reused and 0 is never a valid handle.
    template <u32 Capacity>
    class handle_map {
        public:
        static_assert(Capacity > 0 && Capacity < 0xFFFFFFFFu);

        bool insert(u32 handle, u64 value) {
            if (handle == 0 || handle > Capacity)
                return false;

            entry& slot = entries_[handle - 1];

            if (slot.used)
                return false;

            slot.used  = true;
            slot.value = value;

            return true;
        }

        u32 insert_new(u64 value) {
            for (u32 index = 0; index < Capacity; ++index) {
                if (!entries_[index].used) {
                    entries_[index].used  = true;
                    entries_[index].value = value;

                    return index + 1;
                }
            }

            return 0;
        }

        bool find(u32 handle, u64& value) const {
            if (handle == 0 || handle > Capacity)
                return false;

            const entry& slot = entries_[handle - 1];

            if (!slot.used)
                return false;

            value = slot.value;

            return true;
        }

        bool erase(u32 handle) {
            if (handle == 0 || handle > Capacity)
                return false;

            entry& slot = entries_[handle - 1];

            if (!slot.used)
                return false;

            slot = {};

            return true;
        }

        u32 count() const {
            u32 used = 0;

            for (const entry& slot : entries_) {
                if (slot.used)
                    ++used;
            }

            return used;
        }

        private:
        struct entry {
            u64  value = 0;
            bool used  = false;
        };

        entry entries_[Capacity]{};
    };
} // namespace linuxdrm
