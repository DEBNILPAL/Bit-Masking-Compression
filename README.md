# 32-Bit Test Vector Compression & Decompression (8-Bit Byte-Masking)

This repository implements a dictionary-based and 8-bit byte-group masking compression and decompression pipeline for 32-bit VLSI test vector bitstreams.

---

## Project Files

| File | Description |
| :--- | :--- |
| [encoder.c](encoder.c) | Compresses 32-bit test vectors and writes the exact bit-level compressed stream to `encoded/<filename>` with no extra characters or newlines. |
| [decoder.c](decoder.c) | Imports `encoder.c` via preprocessor wrapping, reads `encoded/<filename>`, reconstructs all vectors, and outputs the original bitstream to `decoded/<filename>`. |
| [embed_modified.c](embed_modified.c) | Analysis tool implementing dictionary selection, intra-dictionary pruning, byte-group masking, and unmasked vector dictionary-promotion optimization. |
| [embed_modified_decoder.c](embed_modified_decoder.c) | Verification harness for validating lossless vector reconstruction across unique dictionary entries and stream order. |
| [embed.c](embed.c) | Original baseline prototype for 8-bit masking compression analysis. |

### Benchmark Datasets
- `adpcm_de.bits`, `adpcm_en.bits`
- `cjpeg.bits`, `djpeg.bits`
- `gsm_to.bits`, `gsm_un.bits`
- `mpeg2dec.bits`, `mpeg2enc.bits`
- `pegwit.bits`

---

## Compression & Bitstream Format

Each 32-bit vector is divided into **4 byte groups** (8 bits each). The encoder builds a frequency-sorted dictionary (`DIC_ENTRY = 8400`), prunes redundant dictionary entries (`maskabilityWithinDictionary`), masks non-dictionary vectors within $\le 2$ differing byte groups (`maskability`), and promotes profitable unmasked vectors into the dictionary (`optimizeUnmasked`) when doing so reduces total bits.

The output bitstream in `encoded/<filename>` consists of:

1. **Active Dictionary Table**: `32 * updatedCount` bits.
2. **Encoded Vector Stream**:
   - **Exact Dictionary Match**: `0` (flag) + `00` (0 masks) + `indexSize` bits.
   - **1-Byte Masked Vector**: `0` (flag) + `01` (1 mask) + `2` position bits + `8` replacement bits + `indexSize` bits.
   - **2-Byte Masked Vector**: `0` (flag) + `10` (2 masks) + `3` pair-index bits (via `pairTable[6][2]`) + `16` replacement bits + `indexSize` bits.
   - **Raw Uncompressed Vector**: `1` (flag) + `32` raw bits.

---

## Build & Run

Compile the encoder and decoder using GCC:

```powershell
gcc -O2 encoder.c -o encoder.exe
gcc -O2 decoder.c -o decoder.exe
```

Run compression and decompression on a benchmark (e.g., `adpcm_de.bits`):

```powershell
.\encoder.exe adpcm_de.bits
.\decoder.exe encoded/adpcm_de.bits
```

Verify lossless reconstruction (Windows):

```powershell
fc.exe /b adpcm_de.bits decoded\adpcm_de.bits
```

---

## Verified Benchmark Results

| Benchmark | Original Bits | Compressed Bits (`encoded/`) | Compression Ratio | Lossless Check (`fc.exe /b`) |
| :--- | :---: | :---: | :---: | :--- |
| `adpcm_de.bits` | 10,624 | 7,617 | **0.72** | `FC: no differences encountered` |
| `adpcm_en.bits` | 10,624 | 7,626 | **0.72** | `FC: no differences encountered` |
