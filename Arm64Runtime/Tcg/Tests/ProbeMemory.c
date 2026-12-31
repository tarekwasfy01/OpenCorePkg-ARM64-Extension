/*
 * Freestanding libc spellings for the standalone OVMF TCG harness.
 * OpenCore uses EDK II IntrinsicLib instead and does not compile this file.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stddef.h>
#include <stdint.h>

void *
memset (void *Destination, int Value, size_t Size)
{
  uint8_t *Bytes = Destination;
  for (size_t Index = 0; Index < Size; ++Index) {
    Bytes[Index] = (uint8_t)Value;
  }
  return Destination;
}

void *
memcpy (void *Destination, const void *Source, size_t Size)
{
  uint8_t *Output = Destination;
  const uint8_t *Input = Source;
  for (size_t Index = 0; Index < Size; ++Index) {
    Output[Index] = Input[Index];
  }
  return Destination;
}

void *
memmove (void *Destination, const void *Source, size_t Size)
{
  uint8_t *Output = Destination;
  const uint8_t *Input = Source;
  if ((uintptr_t)Output <= (uintptr_t)Input) {
    return memcpy (Destination, Source, Size);
  }
  while (Size > 0) {
    --Size;
    Output[Size] = Input[Size];
  }
  return Destination;
}

int
memcmp (const void *Left, const void *Right, size_t Size)
{
  const uint8_t *A = Left;
  const uint8_t *B = Right;
  for (size_t Index = 0; Index < Size; ++Index) {
    if (A[Index] != B[Index]) {
      return (int)A[Index] - (int)B[Index];
    }
  }
  return 0;
}
