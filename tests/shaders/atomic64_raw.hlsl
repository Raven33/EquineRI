// 64-bit atomics on a RWByteAddressBuffer (P121): the Interlocked*64 methods,
// on 16 words the test fills first. Every value uses the high 32 bits, so a
// compiler that truncated an operation to 32 bits would give another result.
// On SPIR-V this needs DXC with the fix (EQUINE_DXC_DIR); see compute.int64_raw_atomics.
#include <equine/root.hlsli>

struct Atomic64RawRoot {
    uint bufferSlot;
};
EQ_ROOT_DATA(Atomic64RawRoot, root);

// Byte offsets of the words (word i at 8 * i), as compute.int64_raw_atomics reads them.
static const uint kAdd = 0;
static const uint kUMax = 8;
static const uint kUMin = 16;
static const uint kSMax = 24;
static const uint kSMin = 32;
static const uint kAnd = 40;
static const uint kOr = 48;
static const uint kXor = 56;
static const uint kExchange = 64;
static const uint kExchangeOriginal = 72;
static const uint kCompareExchange = 80;
static const uint kCompareExchangeWins = 88;
static const uint kCompareExchangeMiss = 96;
static const uint kCompareExchangeMissOriginal = 104;
static const uint kCompareStore = 112;
static const uint kCompareStoreMiss = 120;

// The initial values of the compare words, as the test writes them.
static const uint64_t kCompareInitial = 0xAAAABBBB00000001ull;
static const uint64_t kStoreInitial = 0x1111222200000003ull;
// Differs from the initial values in the high half only.
static const uint64_t kHighBit = 1ull << 40;

[numthreads(64, 1, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    RWByteAddressBuffer buffer = ResourceDescriptorHeap[root.bufferSlot];
    const uint i = id.x;
    const uint64_t value = (uint64_t(i + 1) << 32) | 7;
    // Odd threads positive, even threads negative: the signed and unsigned
    // orders disagree.
    const int64_t signedValue = (i & 1) != 0 ? int64_t(value) : -int64_t(value);
    const uint64_t highBit = 1ull << (32 + (i % 32));

    buffer.InterlockedAdd64(kAdd, value);
    buffer.InterlockedMax64(kUMax, value);
    buffer.InterlockedMin64(kUMin, value);
    buffer.InterlockedMax64(kSMax, signedValue);
    buffer.InterlockedMin64(kSMin, signedValue);
    buffer.InterlockedAnd64(kAnd, ~highBit);
    buffer.InterlockedOr64(kOr, highBit | 1);
    buffer.InterlockedXor64(kXor, value);

    // One thread wins the compare-exchange; the others see its value.
    uint64_t original;
    buffer.InterlockedCompareExchange64(kCompareExchange, kCompareInitial, value, original);
    if (original == kCompareInitial) {
        buffer.InterlockedAdd64(kCompareExchangeWins, 1);
    }

    if (i == 0) {
        uint64_t previous;
        buffer.InterlockedExchange64(kExchange, 0x123456789ABCDEF0ull, previous);
        buffer.Store<uint64_t>(kExchangeOriginal, previous);
        // Same low half as the stored value, other high half: no exchange.
        uint64_t missed;
        buffer.InterlockedCompareExchange64(kCompareExchangeMiss, kCompareInitial ^ kHighBit, 5ull, missed);
        buffer.Store<uint64_t>(kCompareExchangeMissOriginal, missed);
        buffer.InterlockedCompareStore64(kCompareStore, kStoreInitial, 0xCAFEF00D00000009ull);
        buffer.InterlockedCompareStore64(kCompareStoreMiss, kStoreInitial ^ kHighBit, 9ull);
    }
}
