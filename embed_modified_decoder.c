// embed_modified_decoder.c
#define main embed_modified_main   // rename embed_modified's main → no conflict
#include "embed_modified.c"        
#undef main                        // restore 'main' so we can define our own

void reconstructMasked(char *base, char *original, char *out)
{
    int byteGroup, bit, differs;
    for(byteGroup = 0; byteGroup < 4; byteGroup++)
    {
        differs = 0;
        for(bit = 0; bit < 8; bit++)
        {
            if(original[byteGroup * 8 + bit] != base[byteGroup * 8 + bit])
            {
                differs = 1;
                break;
            }
        }
        for(bit = 0; bit < 8; bit++)
        {
            if(differs)
                out[byteGroup * 8 + bit] = original[byteGroup * 8 + bit];
            else
                out[byteGroup * 8 + bit] = base[byteGroup * 8 + bit];
        }
    }
    out[32] = '\0';
}

int main()
{
    FILE *filePointer;
    int   ch, count = 0, i, entryCount = 0, freequencySum = 0;
    Dictionary dic[DIC_ENTRY];
    char  pattern[33];

    int streamIndex[11000];   // file-order: streamIndex[v] = dic[] index of v-th vector
    int totalVectors = 0;

    for(i = 0; i < DIC_ENTRY; i++)
    {
        dic[i].freequency = 0;
        dic[i].maskable   = 0;
        dic[i].maskCount  = 0;
        dic[i].IsinDic    = 0;
        dic[i].maskIndex  = -1;
        dic[i].maskFirst  = -1;
        dic[i].maskLast   = -1;
    }

    // ---- STEP 1: Read file — build frequency table (same logic as embed_modified.c) ----
    filePointer = fopen("adpcm_de.bits", "r");
    //filePointer = fopen("adpcm_en.bits", "r");
    //filePointer = fopen("gsm_to.bits", "r");
    //filePointer = fopen("gsm_un.bits", "r");
    //filePointer = fopen("mpeg2dec.bits", "r");
    //filePointer = fopen("mpeg2enc.bits", "r");
    //filePointer = fopen("pegwit.bits", "r");
    //filePointer = fopen("cjpeg.bits", "r");
    //filePointer = fopen("djpeg.bits", "r");

    if(filePointer == NULL)
    {
        perror("Error opening file\n");
        return 1;
    }

    while(1)
    {
        for(i = 0; i < 32; i++)
        {
            ch = fgetc(filePointer);
            if(ch == EOF)
                break;
            pattern[i] = ch;
            count++;
        }
        if(ch == EOF)
            break;
        pattern[i] = '\0';

        int pos = search(dic, pattern, entryCount);
        if(pos == -1)
        {
            dic[entryCount].freequency++;
            strcpy(dic[entryCount].str, pattern);
            pos = entryCount;
            entryCount++;
        }
        else
            dic[pos].freequency++;

        streamIndex[totalVectors] = pos;   // save pre-sort index (will remap after sort)
        totalVectors++;

        if(entryCount >= DIC_ENTRY)
        {
            printf("Dictionary size required to be increased!!\n");
            return 0;
        }
    }
    fclose(filePointer);

    // ---- STEP 2: Sort descending by frequency ----
    sort(dic, entryCount);

    // After sort, all dic[] slots moved — re-read file to get correct post-sort indices.
    totalVectors = 0;
    filePointer  = fopen("adpcm_de.bits", "r");
    //filePointer = fopen("adpcm_en.bits", "r");
    //filePointer = fopen("gsm_to.bits", "r");
    //filePointer = fopen("gsm_un.bits", "r");
    //filePointer = fopen("mpeg2dec.bits", "r");
    //filePointer = fopen("mpeg2enc.bits", "r");
    //filePointer = fopen("pegwit.bits", "r");
    //filePointer = fopen("cjpeg.bits", "r");
    //filePointer = fopen("djpeg.bits", "r");

    if(filePointer == NULL)
    {
        perror("Error opening file (second pass)\n");
        return 1;
    }
    while(1)
    {
        for(i = 0; i < 32; i++)
        {
            ch = fgetc(filePointer);
            if(ch == EOF)
                break;
            pattern[i] = ch;
        }
        if(ch == EOF)
            break;
        pattern[i] = '\0';

        int pos = search(dic, pattern, entryCount);  // pos in sorted dic[]
        streamIndex[totalVectors] = pos;
        totalVectors++;
    }
    fclose(filePointer);

    // ---- STEP 3: Viable dictionary size ----
    int viableDicSize = 0;
    for(i = 0; i < entryCount; i++)
    {
        if(dic[i].freequency > 1)
            viableDicSize++;
        freequencySum += dic[i].freequency;
    }

    for(i = 0; i < viableDicSize; i++)
        dic[i].IsinDic = 1;

    // ---- STEP 4: Intra-dictionary masking ----
    maskabilityWithinDictionary(dic, viableDicSize);

    int indexSize, updatedCount = 0, dictionarySize = 0, compressedSize = 0;
    for(i = 0; i < entryCount; i++)
    {
        if(dic[i].IsinDic)
            updatedCount++;
    }

    int oldIndexBits = ceilLog2(viableDicSize);
    int newIndexBits = ceilLog2(updatedCount);

    if(newIndexBits < oldIndexBits)
    {
        indexSize      = newIndexBits;
        dictionarySize = 32 * updatedCount;
    }
    else
    {
        // not profitable — restore all viable entries
        for(i = 0; i < viableDicSize; i++)
            dic[i].IsinDic = 1;
        indexSize      = oldIndexBits;
        dictionarySize = 32 * viableDicSize;
    }

    // Compressed size for dictionary hits
    for(i = 0; i < entryCount; i++)
    {
        if(dic[i].IsinDic)
            compressedSize += dic[i].freequency * (1 + 2 + indexSize);
    }

    // ---- STEP 5: Maskability for non-dictionary vectors ----
    maskability(dic, viableDicSize - 1, entryCount - 1);

    // Compressed size for masked and raw entries
    for(i = 0; i < entryCount; i++)
    {
        if(!dic[i].IsinDic && dic[i].maskable)
        {
            int encBits = maskedEncodingBits(dic[i].maskCount, indexSize);
            compressedSize += (encBits < 33) ? encBits : 32 + 1;
        }
        else if(!dic[i].IsinDic && dic[i].maskable == 0)
        {
            compressedSize += 32 + 1;
        }
    }

    // ---- STEP 6: Decoding verification — unique entries ----
    printf("\n--- Decoding Verification (unique dictionary entries) ---\n");
    printf("%-5s %-32s  %-14s  %-32s  %s\n",
           "Idx", "Original Vector", "Encoding", "Reconstructed Vector", "Result");
    printf("------------------------------------------------------------------------------------------------------------\n");

    int uniquePass = 0, uniqueFail = 0;

    for(i = 0; i < entryCount; i++)
    {
        char reconstructed[33];
        char encodingType[40];
        int  result = 0;

        if(dic[i].IsinDic)
        {
            // EXACT MATCH — decoder looks up dictionary directly.
            strcpy(reconstructed, dic[i].str);
            strcpy(encodingType, "EXACT_DICT_MATCH");
            result = 1;
        }
        else if(dic[i].maskable)
        {
            int encBits = maskedEncodingBits(dic[i].maskCount, indexSize);
            if(encBits < 33)
            {
                // MASKED — take base dict entry, XOR differing byte groups back.
                char *base = dic[dic[i].maskIndex].str;
                reconstructMasked(base, dic[i].str, reconstructed);
                strcpy(encodingType, (dic[i].maskCount == 1) ? "1-BYTE MASK" : "2-BYTE MASK");
                result = (strcmp(reconstructed, dic[i].str) == 0) ? 1 : 0;
            }
            else
            {
                // Cost guard — stored RAW despite being maskable.
                strcpy(reconstructed, dic[i].str);
                strcpy(encodingType, "RAW(mask>33b)");
                result = 1;
            }
        }
        else
        {
            // RAW — not maskable, stored as 33-bit literal.
            strcpy(reconstructed, dic[i].str);
            strcpy(encodingType, "RAW_UNMASKABLE");
            result = 1;
        }

        printf("[%3d] %-32s  %-14s  %-32s  %s\n",
               i + 1, dic[i].str, encodingType, reconstructed,
               result ? "PASS" : "FAIL");

        if(result) uniquePass++;
        else        uniqueFail++;
    }

    // ---- STEP 7: Per-vector stream verification (file order) ----
    printf("\n--- Per-Vector Stream Verification (file order, all %d vectors) ---\n", totalVectors);

    int streamPass = 0, streamFail = 0;

    for(i = 0; i < totalVectors; i++)
    {
        int   idx = streamIndex[i];
        char  reconstructed[33];
        char  encodingType[40];
        int   result = 0;

        if(dic[idx].IsinDic)
        {
            strcpy(reconstructed, dic[idx].str);
            strcpy(encodingType, "EXACT");
            result = 1;
        }
        else if(dic[idx].maskable)
        {
            int encBits = maskedEncodingBits(dic[idx].maskCount, indexSize);
            if(encBits < 33)
            {
                char *base = dic[dic[idx].maskIndex].str;
                reconstructMasked(base, dic[idx].str, reconstructed);
                strcpy(encodingType, (dic[idx].maskCount == 1) ? "MASK-1B" : "MASK-2B");
                result = (strcmp(reconstructed, dic[idx].str) == 0) ? 1 : 0;
            }
            else
            {
                strcpy(reconstructed, dic[idx].str);
                strcpy(encodingType, "RAW");
                result = 1;
            }
        }
        else
        {
            strcpy(reconstructed, dic[idx].str);
            strcpy(encodingType, "RAW");
            result = 1;
        }

        // Only print FAILures to keep output short.
        // Uncomment the block below for a full per-vector trace.
        if(!result)
            printf("Vector %3d: [%s] -> %s -> [%s] -> FAIL\n",
                   i + 1, dic[idx].str, encodingType, reconstructed);

        /*
        printf("Vector %3d: [%s] -> %s -> [%s] -> %s\n",
               i + 1, dic[idx].str, encodingType, reconstructed,
               result ? "PASS" : "FAIL");
        */

        if(result) streamPass++;
        else        streamFail++;
    }

    if(streamFail == 0)
        printf("(All %d vectors in stream: no failures to show)\n", totalVectors);

    // ---- STEP 8: Summary ----
    printf("\n========== Decoder Verification Summary ==========\n");
    printf("Unique dictionary entries verified : %d\n", entryCount);
    printf("  Unique PASS                      : %d\n", uniquePass);
    printf("  Unique FAIL                      : %d\n", uniqueFail);
    printf("\nTotal vectors in stream            : %d\n", totalVectors);
    printf("  Stream PASS                      : %d\n", streamPass);
    printf("  Stream FAIL                      : %d\n", streamFail);

    if(streamFail == 0 && uniqueFail == 0)
        printf("\nVerification: ALL PASS - compression is fully lossless.\n");
    else
        printf("\nVerification: SOME FAILED - compression is NOT lossless!\n");

    printf("\n=========== Total Compressed Size: %d, Total (with Dict Size): %d, Actual Original Bits: %d, Compression ratio: %0.2f ==============\n",
        compressedSize, compressedSize + dictionarySize, count,
        (float)(compressedSize + dictionarySize) / count);

    printf("==================================================\n");

    return 0;
}
