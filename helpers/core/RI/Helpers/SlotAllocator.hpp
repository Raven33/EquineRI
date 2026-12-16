#pragma once

// Descriptor slot helper (P41, P42, P59): hands out heap slots and takes them
// back only after the GPU work that may read them is done.

#include <RI/Abi.hpp>
#include <RI/RI.hpp>

#include <vector>

namespace RI::inline EQUINE_RI_ABI::Helpers {

struct SlotAllocator {
    struct Pending {
        uint32 slot = 0;
        TimelinePoint point;
    };
    Queue *queue = nullptr;
    uint32 first = 0;
    uint32 count = 0;
    uint32 next = 0;            // never handed out yet: next .. first + count
    std::vector<uint32> free;   // released and safe to reuse
    std::vector<Pending> pending;
    struct Range {
        uint32 first = 0;
        uint32 count = 0;
        TimelinePoint point;
    };
    std::vector<Range> freeRanges;    // released ranges, safe to reuse
    std::vector<Range> pendingRanges; // released ranges waiting for their point
};

// Slots `first` .. `first + count - 1` of a heap, reused after their last use
// on `queue` is reached.
SlotAllocator createSlotAllocator(Queue &queue, uint32 first, uint32 count);
// A free slot; a programmer error when every slot is in use.
uint32 allocateSlot(SlotAllocator &slots);
// The slot is reused once `lastUse` is reached (P59: never overwrite a slot
// in-flight work may read).
void releaseSlot(SlotAllocator &slots, uint32 slot, TimelinePoint lastUse);
// `count` consecutive slots, for shaders that index a table of descriptors
// from a base slot; returns the first. A released range of at least `count`
// slots is reused first, else the slots come from those never handed out.
// Ranges and single slots never share slots. A programmer error when no range
// fits.
uint32 allocateRange(SlotAllocator &slots, uint32 count);
// The range is reused once `lastUse` is reached, as with releaseSlot.
void releaseRange(SlotAllocator &slots, uint32 first, uint32 count, TimelinePoint lastUse);

} // namespace RI::Helpers
