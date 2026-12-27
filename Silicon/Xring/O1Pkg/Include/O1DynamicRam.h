/** @file
  Dynamic FDT RAM capacity detector for Xiaomi XRING O1 (8 GiB / 12 GiB / 16 GiB).

  BootShim saves ABL's incoming FDT physical address (x0) at 0x100480000 ("O1FDT001").
  In PrePi (before ArmConfigureMmu), GetMemoryMap() parses /memory@0 and /reserved-memory
  from that live FDT to determine the exact Bank 1 usable upper bound and total physical RAM,
  then publishes the result to UEFI Handoff RAM at 0x100480040 ("ODYNRAM1") so DXE drivers
  (O1AcpiDxe EBS scanner, SmBiosTableLib, MemoryMapHelperLib) share the exact same geometry.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef O1_DYNAMIC_RAM_H_
#define O1_DYNAMIC_RAM_H_

#define O1_FDT_HANDOFF_BASE_ADDR   0x100480000ULL
#define O1_FDT_HANDOFF_MAGIC_VAL   0x313030544446314FULL /* "O1FDT001" */

#define O1_RAM_HANDOFF_BASE_ADDR   0x100480040ULL
#define O1_RAM_HANDOFF_MAGIC_VAL   0x314D41524E59444FULL /* "ODYNRAM1" */

#define O1_BANK1_BASE_ADDR         0x100000000ULL
#define O1_MAIN_RAM_START_ADDR     0x10C000000ULL
#define O1_BANK1_TAIL_GUARD_BYTES  0x000002000ULL /* 8 KiB border_prot_mem1 minimum guard */
#define O1_BANK1_MIN_RAW_BYTES     0x040000000ULL /* 1 GiB sanity floor */
#define O1_BANK1_MAX_RAW_BYTES     0x400000000ULL /* 16 GiB sanity ceiling */
#define O1_TOTAL_RAM_MIN_BYTES     0x100000000ULL /* 4 GiB sanity floor */
#define O1_TOTAL_RAM_MAX_BYTES     0x800000000ULL /* 32 GiB sanity ceiling */

#define O1_FDT_MAGIC_BE            0xD00DFEEDU
#define O1_FDT_BEGIN_NODE          1U
#define O1_FDT_END_NODE            2U
#define O1_FDT_PROP                3U
#define O1_FDT_NOP                 4U
#define O1_FDT_END                 9U
#define O1_FDT_MAX_SIZE            (4U * 1024U * 1024U)

typedef struct {
  UINT64    Magic;
  UINT64    Bank1UsableEnd;
  UINT64    TotalRamBytes;
  UINT64    Bank1RawSize;
} O1_RAM_HANDOFF;

static inline
UINT32
O1ReadBe32 (
  IN CONST UINT8  *Ptr
  )
{
  return ((UINT32)Ptr[0] << 24) |
         ((UINT32)Ptr[1] << 16) |
         ((UINT32)Ptr[2] << 8)  |
         (UINT32)Ptr[3];
}

static inline
UINT64
O1ReadBe64 (
  IN CONST UINT8  *Ptr
  )
{
  return ((UINT64)O1ReadBe32 (Ptr) << 32) | (UINT64)O1ReadBe32 (Ptr + 4);
}

static inline
BOOLEAN
O1StrEq (
  IN CONST CHAR8  *A,
  IN CONST CHAR8  *B
  )
{
  while ((*A != '\0') && (*B != '\0')) {
    if (*A != *B) {
      return FALSE;
    }
    A++;
    B++;
  }
  return (*A == '\0') && (*B == '\0');
}

static inline
BOOLEAN
O1StrStartsWith (
  IN CONST CHAR8  *Str,
  IN CONST CHAR8  *Prefix
  )
{
  while (*Prefix != '\0') {
    if (*Str != *Prefix) {
      return FALSE;
    }
    Str++;
    Prefix++;
  }
  return TRUE;
}

static inline
BOOLEAN
O1ParseRamFromFdt (
  IN  CONST UINT8  *Fdt,
  OUT UINT64       *OutBank1UsableEnd,
  OUT UINT64       *OutTotalRamBytes,
  OUT UINT64       *OutBank1RawSize
  )
{
  UINT32  TotalSize;
  UINT32  OffStruct;
  UINT32  OffStrings;
  UINT32  SizeStruct;
  UINT32  SizeStrings;
  UINT32  Pos;
  UINT32  EndPos;
  INT32   Depth;

  BOOLEAN  FoundBank1;
  UINT64   Bank1RawSize;
  UINT64   TotalRam;

  /* Track current node state at depth 1 (/memory* or /reserved-memory) and depth 2 */
  BOOLEAN  InMemNode;
  BOOLEAN  MemIsMemoryType;
  UINT32   MemRegOff;
  UINT32   MemRegLen;

  BOOLEAN  InRsvMem;
  BOOLEAN  InRsvChild;
  BOOLEAN  RsvChildDisabled;
  UINT64   RsvChildStarts[8];
  UINT64   RsvChildSizes[8];
  UINT32   RsvChildRegCount;

  /* Collect all enabled reserved-memory entries overlapping Bank 1 across the FDT */
  UINT64   RsvAllStarts[32];
  UINT32   RsvAllCount;

  if (Fdt == NULL) {
    return FALSE;
  }

  if (O1ReadBe32 (Fdt + 0) != O1_FDT_MAGIC_BE) {
    return FALSE;
  }

  TotalSize   = O1ReadBe32 (Fdt + 4);
  OffStruct   = O1ReadBe32 (Fdt + 8);
  OffStrings  = O1ReadBe32 (Fdt + 12);
  SizeStrings = O1ReadBe32 (Fdt + 32);
  SizeStruct  = O1ReadBe32 (Fdt + 36);

  if ((TotalSize < 40U) || (TotalSize > O1_FDT_MAX_SIZE)) {
    return FALSE;
  }
  if ((OffStruct < 40U) || (OffStruct >= TotalSize) || (SizeStruct > TotalSize - OffStruct)) {
    return FALSE;
  }
  if ((OffStrings < 40U) || (OffStrings >= TotalSize) || (SizeStrings > TotalSize - OffStrings)) {
    return FALSE;
  }

  Pos              = OffStruct;
  EndPos           = OffStruct + SizeStruct;
  Depth            = -1;
  FoundBank1       = FALSE;
  Bank1RawSize     = 0ULL;
  TotalRam         = 0ULL;
  InMemNode        = FALSE;
  MemIsMemoryType  = FALSE;
  MemRegOff        = 0U;
  MemRegLen        = 0U;
  InRsvMem         = FALSE;
  InRsvChild       = FALSE;
  RsvChildDisabled = FALSE;
  RsvChildRegCount = 0U;
  RsvAllCount      = 0U;

  while (Pos + 4U <= EndPos) {
    UINT32  Token = O1ReadBe32 (Fdt + Pos);
    Pos += 4U;

    if (Token == O1_FDT_NOP) {
      continue;
    }
    if (Token == O1_FDT_END) {
      break;
    }

    if (Token == O1_FDT_BEGIN_NODE) {
      CONST CHAR8  *Name = (CONST CHAR8 *)(Fdt + Pos);
      UINT32       NameLen = 0U;

      while ((Pos + NameLen < EndPos) && (Fdt[Pos + NameLen] != 0)) {
        NameLen++;
      }
      if (Pos + NameLen >= EndPos) {
        return FALSE;
      }
      Pos = (Pos + NameLen + 1U + 3U) & ~3U;
      Depth++;

      if (Depth == 1) {
        if (O1StrEq (Name, "memory") || O1StrStartsWith (Name, "memory@")) {
          InMemNode       = TRUE;
          MemIsMemoryType = O1StrStartsWith (Name, "memory@");
          MemRegOff       = 0U;
          MemRegLen       = 0U;
        } else if (O1StrEq (Name, "reserved-memory")) {
          InRsvMem = TRUE;
        }
      } else if ((Depth == 2) && InRsvMem) {
        InRsvChild       = TRUE;
        RsvChildDisabled = FALSE;
        RsvChildRegCount = 0U;
      }
    } else if (Token == O1_FDT_END_NODE) {
      if ((Depth == 2) && InRsvChild) {
        if (!RsvChildDisabled) {
          UINT32  Idx;
          for (Idx = 0U; Idx < RsvChildRegCount; Idx++) {
            if ((RsvChildSizes[Idx] > 0ULL) &&
                (RsvChildStarts[Idx] >= O1_MAIN_RAM_START_ADDR) &&
                (RsvAllCount < 32U))
            {
              RsvAllStarts[RsvAllCount++] = RsvChildStarts[Idx];
            }
          }
        }
        InRsvChild = FALSE;
      } else if (Depth == 1) {
        if (InMemNode && MemIsMemoryType && (MemRegLen >= 16U) && ((MemRegLen % 16U) == 0U)) {
          UINT32  Off;
          for (Off = 0U; Off + 16U <= MemRegLen; Off += 16U) {
            UINT64  Base = O1ReadBe64 (Fdt + MemRegOff + Off);
            UINT64  Size = O1ReadBe64 (Fdt + MemRegOff + Off + 8U);
            if (Size == 0ULL) {
              continue;
            }
            TotalRam += Size;
            if ((Base == O1_BANK1_BASE_ADDR) &&
                (Size >= O1_BANK1_MIN_RAW_BYTES) &&
                (Size <= O1_BANK1_MAX_RAW_BYTES))
            {
              FoundBank1   = TRUE;
              Bank1RawSize = Size;
            }
          }
        }
        InMemNode = FALSE;
        InRsvMem  = FALSE;
      }
      if (Depth >= 0) {
        Depth--;
      }
    } else if (Token == O1_FDT_PROP) {
      UINT32       PropLen;
      UINT32       NameOff;
      UINT32       ValPos;
      CONST CHAR8  *PropName;

      if (Pos + 8U > EndPos) {
        return FALSE;
      }
      PropLen = O1ReadBe32 (Fdt + Pos);
      NameOff = O1ReadBe32 (Fdt + Pos + 4U);
      Pos    += 8U;
      ValPos  = Pos;

      if ((PropLen > EndPos - Pos) || (NameOff >= SizeStrings)) {
        return FALSE;
      }
      Pos = (Pos + PropLen + 3U) & ~3U;

      PropName = (CONST CHAR8 *)(Fdt + OffStrings + NameOff);

      if ((Depth == 1) && InMemNode) {
        if (O1StrEq (PropName, "device_type") && (PropLen >= 6U) &&
            O1StrStartsWith ((CONST CHAR8 *)(Fdt + ValPos), "memory"))
        {
          MemIsMemoryType = TRUE;
        } else if (O1StrEq (PropName, "reg")) {
          MemRegOff = ValPos;
          MemRegLen = PropLen;
        }
      } else if ((Depth == 2) && InRsvChild) {
        if (O1StrEq (PropName, "status") && (PropLen >= 8U) &&
            O1StrStartsWith ((CONST CHAR8 *)(Fdt + ValPos), "disabled"))
        {
          RsvChildDisabled = TRUE;
        } else if (O1StrEq (PropName, "reg") && (PropLen >= 16U) && ((PropLen % 16U) == 0U)) {
          UINT32  Off;
          for (Off = 0U; (Off + 16U <= PropLen) && (RsvChildRegCount < 8U); Off += 16U) {
            RsvChildStarts[RsvChildRegCount] = O1ReadBe64 (Fdt + ValPos + Off);
            RsvChildSizes[RsvChildRegCount]  = O1ReadBe64 (Fdt + ValPos + Off + 8U);
            RsvChildRegCount++;
          }
        }
      }
    } else {
      return FALSE;
    }
  }

  if (!FoundBank1) {
    return FALSE;
  }

  {
    UINT64  Bank1RawEnd    = O1_BANK1_BASE_ADDR + Bank1RawSize;
    UINT64  Bank1UsableEnd = Bank1RawEnd - O1_BANK1_TAIL_GUARD_BYTES;
    UINT32  Idx;

    for (Idx = 0U; Idx < RsvAllCount; Idx++) {
      UINT64  RStart = RsvAllStarts[Idx];
      if ((RStart >= O1_MAIN_RAM_START_ADDR) && (RStart < Bank1UsableEnd)) {
        Bank1UsableEnd = RStart;
      }
    }

    Bank1UsableEnd &= ~0xFFFULL;
    if (Bank1UsableEnd <= O1_MAIN_RAM_START_ADDR + 0x10000000ULL) {
      return FALSE;
    }

    *OutBank1UsableEnd = Bank1UsableEnd;
    *OutTotalRamBytes  = TotalRam;
    *OutBank1RawSize   = Bank1RawSize;
  }

  return TRUE;
}

static inline
UINT64
O1DetectAndPublishDynamicRam (
  IN UINT64  DefaultBank1UsableEnd,
  IN UINT64  DefaultTotalRamBytes
  )
{
  volatile O1_RAM_HANDOFF  *RamHandoff = (volatile O1_RAM_HANDOFF *)(UINTN)O1_RAM_HANDOFF_BASE_ADDR;
  UINT64                   Bank1UsableEnd;
  UINT64                   TotalRamBytes;
  UINT64                   Bank1RawSize;

  if ((RamHandoff->Magic == O1_RAM_HANDOFF_MAGIC_VAL) &&
      (RamHandoff->Bank1UsableEnd > O1_MAIN_RAM_START_ADDR) &&
      (RamHandoff->Bank1UsableEnd <= O1_BANK1_BASE_ADDR + O1_BANK1_MAX_RAW_BYTES))
  {
    return RamHandoff->Bank1UsableEnd;
  }

  {
    volatile UINT64  *FdtHandoff = (volatile UINT64 *)(UINTN)O1_FDT_HANDOFF_BASE_ADDR;

    Bank1UsableEnd = DefaultBank1UsableEnd;
    TotalRamBytes  = DefaultTotalRamBytes;
    Bank1RawSize   = DefaultBank1UsableEnd - O1_BANK1_BASE_ADDR + O1_BANK1_TAIL_GUARD_BYTES;

    if (FdtHandoff[0] == O1_FDT_HANDOFF_MAGIC_VAL) {
      UINT64  FdtPa = FdtHandoff[1];
      if ((FdtPa >= 0x000100000ULL) && (FdtPa < 0x100000000ULL) && ((FdtPa & 0x7ULL) == 0ULL)) {
        UINT64  DetEnd   = 0ULL;
        UINT64  DetTotal = 0ULL;
        UINT64  DetRaw   = 0ULL;
        if (O1ParseRamFromFdt ((CONST UINT8 *)(UINTN)FdtPa, &DetEnd, &DetTotal, &DetRaw)) {
          Bank1UsableEnd = DetEnd;
          Bank1RawSize   = DetRaw;
          if ((DetTotal >= O1_TOTAL_RAM_MIN_BYTES) && (DetTotal <= O1_TOTAL_RAM_MAX_BYTES)) {
            TotalRamBytes = DetTotal;
          }
        }
      }
    }

    RamHandoff->Bank1UsableEnd = Bank1UsableEnd;
    RamHandoff->TotalRamBytes  = TotalRamBytes;
    RamHandoff->Bank1RawSize   = Bank1RawSize;
    RamHandoff->Magic          = O1_RAM_HANDOFF_MAGIC_VAL;
#ifdef __aarch64__
    __asm__ volatile ("dc cvac, %0\n\tdsb sy" : : "r" (RamHandoff) : "memory");
#endif
  }

  return Bank1UsableEnd;
}

static inline
UINT64
O1GetDetectedBank1UsableEnd (
  IN UINT64  DefaultBank1UsableEnd
  )
{
  volatile O1_RAM_HANDOFF  *RamHandoff = (volatile O1_RAM_HANDOFF *)(UINTN)O1_RAM_HANDOFF_BASE_ADDR;

  if ((RamHandoff->Magic == O1_RAM_HANDOFF_MAGIC_VAL) &&
      (RamHandoff->Bank1UsableEnd > O1_MAIN_RAM_START_ADDR) &&
      (RamHandoff->Bank1UsableEnd <= O1_BANK1_BASE_ADDR + O1_BANK1_MAX_RAW_BYTES))
  {
    return RamHandoff->Bank1UsableEnd;
  }
  return DefaultBank1UsableEnd;
}

static inline
UINT64
O1GetDetectedTotalRamBytes (
  IN UINT64  DefaultTotalRamBytes
  )
{
  volatile O1_RAM_HANDOFF  *RamHandoff = (volatile O1_RAM_HANDOFF *)(UINTN)O1_RAM_HANDOFF_BASE_ADDR;

  if ((RamHandoff->Magic == O1_RAM_HANDOFF_MAGIC_VAL) &&
      (RamHandoff->TotalRamBytes >= O1_TOTAL_RAM_MIN_BYTES) &&
      (RamHandoff->TotalRamBytes <= O1_TOTAL_RAM_MAX_BYTES))
  {
    return RamHandoff->TotalRamBytes;
  }
  return DefaultTotalRamBytes;
}

#endif /* O1_DYNAMIC_RAM_H_ */
