
import struct
import random

N = 1000000
# Generate 1M sorted uint64s
data = sorted([random.randint(0, 10**18) for _ in range(N)])

with open('data/dummy_data', 'wb') as f:
    # Write size first
    f.write(struct.pack('Q', N))
    # Write data
    for num in data:
        f.write(struct.pack('Q', num))

print(f"Created data/dummy_data with {N} uint64s")
