// Implements SlotAllocator.hpp (P41, P59): heap slots reused only after their
// last use's timeline point.

#include <RI/Helpers/SlotAllocator.hpp>

#include <format>

namespace RI::inline EQUINE_RI_ABI::Helpers {

SlotAllocator createSlotAllocator(Queue &queue, uint32 first, uint32 count) {
    SlotAllocator slots;
    slots.queue = &queue;
    slots.first = first;
    slots.count = count;
    slots.next = first;
    return slots;
}

uint32 allocateSlot(SlotAllocator &slots) {
    for (size_t i = 0; i < slots.pending.size();) {
        if (isReached(*slots.queue, slots.pending[i].point)) {
            slots.free.push_back(slots.pending[i].slot);
            slots.pending[i] = slots.pending.back();
            slots.pending.pop_back();
        } else {
            ++i;
        }
    }
    if (!slots.free.empty()) {
        const uint32 slot = slots.free.back();
        slots.free.pop_back();
        return slot;
    }
    if (slots.next < slots.first + slots.count) {
        return slots.next++;
    }
    reportError(ErrorCategory::eProgrammerError,
                std::format("Helpers::allocateSlot: all {} slots are in use or waiting for the GPU", slots.count));
}

void releaseSlot(SlotAllocator &slots, uint32 slot, TimelinePoint lastUse) {
    slots.pending.push_back({slot, lastUse});
}

uint32 allocateRange(SlotAllocator &slots, uint32 count) {
    if (count == 0) {
        reportError(ErrorCategory::eProgrammerError, "Helpers::allocateRange: count is 0");
    }
    for (size_t i = 0; i < slots.pendingRanges.size();) {
        if (isReached(*slots.queue, slots.pendingRanges[i].point)) {
            slots.freeRanges.push_back(slots.pendingRanges[i]);
            slots.pendingRanges[i] = slots.pendingRanges.back();
            slots.pendingRanges.pop_back();
        } else {
            ++i;
        }
    }
    for (size_t i = 0; i < slots.freeRanges.size(); ++i) {
        SlotAllocator::Range &range = slots.freeRanges[i];
        if (range.count >= count) {
            const uint32 first = range.first;
            range.first += count;
            range.count -= count;
            if (range.count == 0) {
                range = slots.freeRanges.back();
                slots.freeRanges.pop_back();
            }
            return first;
        }
    }
    if (count <= slots.first + slots.count - slots.next) {
        const uint32 first = slots.next;
        slots.next += count;
        return first;
    }
    reportError(ErrorCategory::eProgrammerError,
                std::format("Helpers::allocateRange: no {} consecutive slots are free among {}", count, slots.count));
}

void releaseRange(SlotAllocator &slots, uint32 first, uint32 count, TimelinePoint lastUse) {
    slots.pendingRanges.push_back({first, count, lastUse});
}

} // namespace RI::Helpers
