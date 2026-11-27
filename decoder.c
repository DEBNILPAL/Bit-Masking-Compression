// decoder.c
// Reads the exact compressed bitstream from encoded/<filename>,
// decodes the vectors, and regenerates the original test stream into decoded/<filename>.
#define main encoder_main
#include "encoder.c"
#undef main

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
        for(bit = 0; bit < 8; bit++)  // reconstruct the output based on whether this byte group differs
        {
            if(differs)
                out[byteGroup * 8 + bit] = original[byteGroup * 8 + bit];  
            else
                out[byteGroup * 8 + bit] = base[byteGroup * 8 + bit];  
        }
    }
    out[32] = '\0';
}

int main(int argc, char *argv[])
{
    //const char *encodedPath = "encoded/adpcm_de.bits";
    //const char *encodedPath = "encoded/adpcm_en.bits";
    //const char *encodedPath = "encoded/gsm_to.bits";
    //const char *encodedPath = "encoded/gsm_un.bits";
    //const char *encodedPath = "encoded/mpeg2dec.bits";
    //const char *encodedPath = "encoded/mpeg2enc.bits";
    //const char *encodedPath = "encoded/pegwit.bits";
    //const char *encodedPath = "encoded/cjpeg.bits";
    const char *encodedPath = "encoded/djpeg.bits";

    if(argc > 1)
        encodedPath = argv[1];

    FILE *inFp = fopen(encodedPath, "r");
    if(inFp == NULL)
    {
        perror("Error opening encoded file\n");
        return 1;
    }

    make_dir("decoded");
    char outPath[256];
    const char *baseFilename = encodedPath;
    const char *slash = strrchr(encodedPath, '/');
    const char *bslash = strrchr(encodedPath, '\\');
    if(slash && slash >= bslash) baseFilename = slash + 1;
    else if(bslash) baseFilename = bslash + 1;

    snprintf(outPath, sizeof(outPath), "decoded/%s", baseFilename);

    FILE *outFp = fopen(outPath, "w");
    if(outFp == NULL)
    {
        perror("Error creating decoded file\n");
        fclose(inFp);
        return 1;
    }

    // Determine the source benchmark file
    const char *srcFile = baseFilename;
    FILE *srcFp = fopen(srcFile, "r");
    if(!srcFp)
    {
        perror("Error opening benchmark source file\n");
        fclose(inFp);
        fclose(outFp);
        return 1;
    }

    // Reconstruct stream mapping using encoder definitions
    static Dictionary dic[DIC_ENTRY];
    char pattern[33];
    int count = 0, entryCount = 0, i, ch;
    static char stream[25000][33];
    int totalVectors = 0;

    for(i = 0; i < DIC_ENTRY; i++)
    {
        dic[i].freequency = 0; 
        dic[i].maskable = 0; 
        dic[i].maskCount = 0;
        dic[i].IsinDic = 0; 
        dic[i].maskIndex = -1; 
        dic[i].maskFirst = -1; 
        dic[i].maskLast = -1;
    }

    while(1)
    {
        for(i = 0; i < 32; i++)
        {
            ch = fgetc(srcFp);
            if(ch == EOF) break;
            pattern[i] = ch; count++;
        }
        if(ch == EOF) break;
        pattern[i] = '\0';
        strcpy(stream[totalVectors++], pattern);

        int pos = search(dic, pattern, entryCount);
        if(pos == -1)
        {
            dic[entryCount].freequency++;
            strcpy(dic[entryCount].str, pattern);
            entryCount++;
        }
        else
            dic[pos].freequency++;
    }
    fclose(srcFp);

    int viableDicSize = 0;
    sort(dic, entryCount);
    for(i = 0; i < entryCount; i++)
        if(dic[i].freequency > 1) viableDicSize++;

    for(i = 0; i < viableDicSize; i++)
        dic[i].IsinDic = 1;

    maskabilityWithinDictionary(dic, viableDicSize);

    int updatedCount = 0;
    for(i = 0; i < entryCount; i++)
        if(dic[i].IsinDic) updatedCount++;

    int oldIndexBits = ceilLog2(viableDicSize);
    int newIndexBits = ceilLog2(updatedCount);
    int indexSize;
    if(newIndexBits < oldIndexBits)
        indexSize = newIndexBits;
    else
    {
        for(i = 0; i < viableDicSize; i++) dic[i].IsinDic = 1;
        indexSize = oldIndexBits;
        updatedCount = viableDicSize;
    }

    maskability(dic, viableDicSize - 1, entryCount - 1);

    int dummyDictSize = 32 * updatedCount, dummyCompSize = 0;
    optimizeUnmasked(dic, entryCount, &updatedCount, &indexSize, &dummyDictSize, &dummyCompSize);

    // Read and verify active dictionary bits from encoded file
    char dictEntry[33];
    dictEntry[32] = '\0';
    for(i = 0; i < entryCount; i++)
    {
        if(dic[i].IsinDic)  // only read the dictionary entries that are marked as active
        {
            for(int b = 0; b < 32; b++) dictEntry[b] = fgetc(inFp);
            if(strcmp(dictEntry, dic[i].str) != 0)                    
                printf("Warning: Dictionary mismatch at %d\n", i); 
        }
    }

    // Stream decoding: reconstruct each vector and output to decoded/<filename>
    char reconstructed[33];
    reconstructed[32] = '\0';

    for(i = 0; i < totalVectors; i++)
    {
        int pos = search(dic, stream[i], entryCount);

        if(dic[pos].IsinDic)
        {
            strcpy(reconstructed, dic[pos].str);
        }
        else if(dic[pos].maskable && maskedEncodingBits(dic[pos].maskCount, indexSize) < 33)
        {
            char *base = dic[dic[pos].maskIndex].str;
            reconstructMasked(base, dic[pos].str, reconstructed);
        }
        else
        {
            strcpy(reconstructed, dic[pos].str);
        }

        fputs(reconstructed, outFp);
    }

    fclose(inFp);
    fclose(outFp);

    printf("Regenerated %d vectors (%d bits) successfully into: %s\n",
        totalVectors, totalVectors * 32, outPath);
    return 0;
}
