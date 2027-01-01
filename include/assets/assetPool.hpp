#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "assetHandle.hpp"

namespace Cthulhu::Assets
{
void logAssetOverRelease(std::string_view key);

template <typename T, typename Deleter = std::default_delete<T>> class AssetPool
{
  public:
    using Handle = AssetHandle<T>;
    using Ptr = std::unique_ptr<T, Deleter>;

    [[nodiscard]] Handle find(const std::string &key) const
    {
        auto it = indexByKey.find(key);
        if (it == indexByKey.end())
        {
            return Handle{};
        }
        return Handle{it->second, slots[it->second].generation};
    }

    [[nodiscard]] Handle insert(const std::string &key, Ptr value)
    {
        uint32_t index = 0;
        if (!freeSlots.empty())
        {
            index = freeSlots.back();
            freeSlots.pop_back();
        }
        else
        {
            index = static_cast<uint32_t>(slots.size());
            slots.emplace_back();
            slots.back().generation = 1;
        }

        auto &slot = slots[index];
        slot.key = key;
        slot.refCount = 0;
        slot.alive = true;
        slot.value = std::move(value);

        indexByKey[key] = index;
        return Handle{index, slot.generation};
    }

    [[nodiscard]] T *get(Handle handle)
    {
        return isAlive(handle) ? slots[handle.index].value.get() : nullptr;
    }

    [[nodiscard]] const T *get(Handle handle) const
    {
        return isAlive(handle) ? slots[handle.index].value.get() : nullptr;
    }

    bool replace(Handle handle, Ptr value)
    {
        if (!isAlive(handle))
        {
            return false;
        }
        slots[handle.index].value = std::move(value);
        return true;
    }

    bool addRef(Handle handle) noexcept
    {
        if (!isAlive(handle))
        {
            return false;
        }
        ++slots[handle.index].refCount;
        return true;
    }

    void release(Handle handle)
    {
        if (!isAlive(handle))
        {
            return;
        }
        auto &slot = slots[handle.index];
        if (slot.refCount == 0)
        {
            logAssetOverRelease(slot.key);
            return;
        }
        --slot.refCount;
    }

    bool renameKey(const std::string &oldKey, const std::string &newKey)
    {
        auto it = indexByKey.find(oldKey);
        if (it == indexByKey.end() || indexByKey.contains(newKey))
        {
            return false;
        }

        const uint32_t index = it->second;
        indexByKey.erase(it);
        indexByKey[newKey] = index;
        slots[index].key = newKey;
        return true;
    }

    [[nodiscard]] uint32_t refCount(Handle handle) const noexcept
    {
        return isAlive(handle) ? slots[handle.index].refCount : 0;
    }

    [[nodiscard]] uint32_t totalRefCount() const noexcept
    {
        uint32_t total = 0;
        for (const auto &slot : slots)
        {
            if (slot.alive)
            {
                total += slot.refCount;
            }
        }
        return total;
    }

    [[nodiscard]] std::size_t liveCount() const noexcept
    {
        return indexByKey.size();
    }

    [[nodiscard]] std::vector<std::string> collectUnused()
    {
        std::vector<std::string> unloadedKeys;
        for (uint32_t index = 0; index < static_cast<uint32_t>(slots.size()); ++index)
        {
            auto &slot = slots[index];
            if (!slot.alive || slot.refCount != 0)
            {
                continue;
            }

            indexByKey.erase(slot.key);
            unloadedKeys.push_back(std::move(slot.key));
            slot.key.clear();
            slot.value.reset();
            slot.alive = false;

            if (slot.generation != std::numeric_limits<uint32_t>::max())
            {
                ++slot.generation;
                freeSlots.push_back(index);
            }
        }
        return unloadedKeys;
    }

    void clear()
    {
        indexByKey.clear();
        freeSlots.clear();

        for (uint32_t index = 0; index < static_cast<uint32_t>(slots.size()); ++index)
        {
            auto &slot = slots[index];
            slot.value.reset();

            if (slot.alive && slot.generation != std::numeric_limits<uint32_t>::max())
            {
                ++slot.generation;
            }

            slot.key.clear();
            slot.refCount = 0;
            slot.alive = false;

            if (slot.generation != std::numeric_limits<uint32_t>::max())
            {
                freeSlots.push_back(index);
            }
        }
    }

  private:
    struct Slot
    {
        std::string key;
        uint32_t generation = 0;
        uint32_t refCount = 0;
        bool alive = false;
        Ptr value{};
    };

    [[nodiscard]] bool isAlive(Handle handle) const noexcept
    {
        return handle.generation != 0 && handle.index < slots.size() && slots[handle.index].alive &&
               slots[handle.index].generation == handle.generation;
    }

    std::vector<Slot> slots;
    std::vector<uint32_t> freeSlots;
    std::unordered_map<std::string, uint32_t> indexByKey;
};
} // namespace Cthulhu::Assets