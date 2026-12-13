// encoder.c
// Saves the EXACT reported compressed bitstream into encoded/<filename>.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#ifdef _WIN32
#include <direct.h>
#define make_dir(d) _mkdir(d)
#else
#include <sys/stat.h>
#define make_dir(d) mkdir(d, 0777)
#endif

#define DIC_ENTRY 8400

typedef struct
{
    int freequency;
    char str[33];
    int IsinDic;
    int maskable;
    int maskCount;
    int maskIndex;
    int maskFirst;
    int maskLast;
} Dictionary;

static const int pairTable[6][2] = {
    {0, 1}, {0, 2}, {0, 3}, {1, 2}, {1, 3}, {2, 3}
};

int ceilLog2(int n)
{
    if (n <= 1) return 0;
    int count = 0;
    n--;
    while (n > 0) { n >>= 1; count++; }
    return count;
}

int search(Dictionary dic[], char pattern[], int n)
{
    int i;
    for(i = 0; i < n; i++)
        if(strcmp(dic[i].str, pattern) == 0) return i;
    return -1;
}

void sort(Dictionary dic[], int n)
{
    int i, j;
    for(i = 0; i < n; i++)
        for(j = 0; j < n - i - 1; j++)
            if(dic[j].freequency < dic[j + 1].freequency)
            {
                Dictionary temp = dic[j]; 
                dic[j] = dic[j + 1]; 
                dic[j + 1] = temp;
            }
}

int countDifferingBytes(char *a, char *b)
{
    int byteGroup, bit, differs, count = 0;
    for(byteGroup = 0; byteGroup < 4; byteGroup++)
    {
        differs = 0;
        for(bit = 0; bit < 8; bit++)
            if(a[byteGroup * 8 + bit] != b[byteGroup * 8 + bit]) { 
                differs = 1; break; 
            }
        count += differs;
    }
    return count;
}

int positionBits(int maskCount)
{
    //return ceilLog2(4 * maskCount + 1);
    if (maskCount == 1) return 2;
    else if(maskCount == 2) return 3;
    return 0;
}

int maskedEncodingBits(int maskCount, int indexSize)
{
    return 1 + 2 + positionBits(maskCount) + 8 * maskCount + indexSize;
}

void maskabilityWithinDictionary(Dictionary dic[], int n)
{
    int i, j, k;
    int diffBytes, bestDiff, bestJ;
    int firstIndex, lastIndex;
    static int usedAsBase[DIC_ENTRY];
    for(i = 0; i < n; i++) usedAsBase[i] = 0;

    for(i = n - 1; i > 0; i--)
    {
        if(usedAsBase[i]) continue;
        bestDiff = 5;
        bestJ    = -1;

        for(j = 0; j < n; j++)
        {
            if((j == i) || dic[j].IsinDic == 0)
                continue;
            diffBytes = countDifferingBytes(dic[i].str, dic[j].str);
            if(diffBytes > 0 && diffBytes <= 2 && diffBytes < bestDiff)
            {
                bestDiff = diffBytes;
                bestJ    = j;
            }
        }

        if(bestJ != -1)
        {
            firstIndex = -1;
            lastIndex  = -1;
            for(k = 0; k < 32; k++)
            {
                if(dic[i].str[k] != dic[bestJ].str[k])
                {
                    if(firstIndex == -1) firstIndex = k;
                    lastIndex = k;
                }
            }

            dic[i].maskable  = 1;
            dic[i].maskCount = bestDiff;
            dic[i].IsinDic   = 0;
            dic[i].maskIndex = bestJ;
            dic[i].maskFirst = firstIndex;
            dic[i].maskLast  = lastIndex;
            usedAsBase[bestJ] = 1;
        }
    }
}

void maskability(Dictionary dic[], int low, int high)
{
    int i, j, k;
    int diffBytes, bestDiff, bestJ;
    int firstIndex, lastIndex;

    for(i = high; i >= low; i--)
    {
        bestDiff = 5;
        bestJ    = -1;

        for(j = 0; j <= low; j++)
        {
            if(dic[j].IsinDic == 0)
                continue;
            diffBytes = countDifferingBytes(dic[i].str, dic[j].str);
            if(diffBytes > 0 && diffBytes <= 2 && diffBytes < bestDiff)
            {
                bestDiff = diffBytes;
                bestJ    = j;
            }
        }

        if(bestJ != -1)
        {
            firstIndex = -1;
            lastIndex  = -1;
            for(k = 0; k < 32; k++)
            {
                if(dic[i].str[k] != dic[bestJ].str[k])
                {
                    if(firstIndex == -1) firstIndex = k;
                    lastIndex = k;
                }
            }

            dic[i].maskable  = 1;
            dic[i].maskCount = bestDiff;
            dic[i].maskIndex = bestJ;
            dic[i].maskFirst = firstIndex;
            dic[i].maskLast  = lastIndex;
        }
    }
}

void optimizeUnmasked(Dictionary dic[], int entryCount, int *pUpdatedCount, int *pIndexSize, int *pDictionarySize, int *pCompressedSize)
{
    int updatedCount = *pUpdatedCount;
    int indexSize = *pIndexSize;
    int dictionarySize = *pDictionarySize;
    int compressedSize = *pCompressedSize;

    while(1)
    {
        int bestCand = -1;
        int maxGain = 0;
        int nextIndexBits = ceilLog2(updatedCount + 1);

        for(int i = 0; i < entryCount; i++)
        {
            if(!dic[i].IsinDic && dic[i].maskable == 0)
            {
                int selfCostBefore = dic[i].freequency * 33;
                int selfCostAfter  = 32 + dic[i].freequency * (1 + 2 + nextIndexBits);
                int gain = selfCostBefore - selfCostAfter;

                if(nextIndexBits > indexSize)
                {
                    int penalty = 0;
                    for(int k = 0; k < entryCount; k++)
                    {
                        if(dic[k].IsinDic || dic[k].maskable)
                            penalty += dic[k].freequency;
                    }
                    gain -= penalty;
                }

                for(int j = 0; j < entryCount; j++)
                {
                    if(j != i && !dic[j].IsinDic && dic[j].maskable == 0)
                    {
                        int diff = countDifferingBytes(dic[j].str, dic[i].str);
                        if(diff > 0 && diff <= 2)
                        {
                            int enc = maskedEncodingBits(diff, nextIndexBits);
                            if(enc < 33)
                            {
                                gain += (33 - enc) * dic[j].freequency;
                            }
                        }
                    }
                }

                if(gain > maxGain)
                {
                    maxGain  = gain;
                    bestCand = i;
                }
            }
        }

        if(bestCand != -1 && maxGain > 0)
        {
            dic[bestCand].IsinDic  = 1;
            dic[bestCand].maskable = 0;
            updatedCount++;

            if(nextIndexBits > indexSize)
            {
                for(int k = 0; k < entryCount; k++)
                {
                    if(k != bestCand && (dic[k].IsinDic || dic[k].maskable))
                        compressedSize += dic[k].freequency;
                }
                indexSize = nextIndexBits;
            }

            dictionarySize = 32 * updatedCount;
            compressedSize += dic[bestCand].freequency * (1 + 2 + indexSize);

            for(int j = 0; j < entryCount; j++)
            {
                if(j != bestCand && !dic[j].IsinDic && dic[j].maskable == 0)
                {
                    int diff = countDifferingBytes(dic[j].str, dic[bestCand].str);
                    if(diff > 0 && diff <= 2)
                    {
                        int enc = maskedEncodingBits(diff, indexSize);
                        if(enc < 33)
                        {
                            int firstIdx = -1, lastIdx = -1;
                            for(int k = 0; k < 32; k++)
                            {
                                if(dic[j].str[k] != dic[bestCand].str[k])
                                {
                                    if(firstIdx == -1) firstIdx = k;
                                    lastIdx = k;
                                }
                            }
                            dic[j].maskable  = 1;
                            dic[j].maskCount = diff;
                            dic[j].maskIndex = bestCand;
                            dic[j].maskFirst = firstIdx;
                            dic[j].maskLast  = lastIdx;
                            compressedSize  += enc * dic[j].freequency;
                        }
                    }
                }
            }
        }
        else
        {
            break;
        }
    }

    *pUpdatedCount   = updatedCount;
    *pIndexSize      = indexSize;
    *pDictionarySize = dictionarySize;
    *pCompressedSize = compressedSize;
}

void writeBits(FILE *fp, unsigned int val, int width)
{
    int i;
    for(i = width - 1; i >= 0; i--)
        fputc(((val >> i) & 1) ? '1' : '0', fp);
}

int main(int argc, char *argv[])
{
    FILE *filePointer;
    int ch, count = 0, i, entryCount = 0, freequencySum = 0;
    Dictionary dic[DIC_ENTRY];
    char pattern[33];

    static char stream[25000][33];                 // static c array to store 32 + 1 bit raw vectors
    int totalVectors = 0;

    //const char *filename = "adpcm_de.bits";
    //const char *filename = "adpcm_en.bits"; // DIC_ENTRY = 1000
    const char *filename = "gsm_to.bits";   // DIC_ENTRY = 4400
    //const char *filename = "gsm_un.bits";   // DIC_ENTRY = 4400
    //const char *filename = "mpeg2dec.bits"; // DIC_ENTRY = 5500
    //const char *filename = "mpeg2enc.bits"; // DIC_ENTRY = 7500
    //const char *filename = "pegwit.bits";   // DIC_ENTRY = 4000
    //const char *filename = "cjpeg.bits";    // DIC_ENTRY = 7000
    //const char *filename = "djpeg.bits";    // DIC_ENTRY = 8400

    if(argc > 1)
        filename = argv[1];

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

    filePointer = fopen(filename, "r");
    if(filePointer == NULL)
    {
        perror("Error opening file\n");
        return 1;
    }

    while(1)            // this is for chunking the bitstreams into 32 bit vectors and calculate the frequency of each vector and store it in dic[] array
    {
        for(i = 0; i < 32; i++)         // Doing 32 bits chunk here
        {
            ch = fgetc(filePointer);
            if(ch == EOF) break;
            pattern[i] = ch;
            count++;
        }
        if(ch == EOF) break;
        pattern[i] = '\0';

        strcpy(stream[totalVectors++], pattern);      // put inside stream array and increase totalVectors count

        int pos = search(dic, pattern, entryCount);   // try to get the position of pattern in dic[] array, weather it is present or not
        if(pos == -1)
        {
            dic[entryCount].freequency++;
            strcpy(dic[entryCount].str, pattern);
            entryCount++;
        }
        else
            dic[pos].freequency++;

        if(entryCount >= DIC_ENTRY)
        {
            printf("Dictionary size required to be increased!!\n");
            fclose(filePointer);
            return 0;
        }
    }
    fclose(filePointer);

    int viableDicSize = 0;
    sort(dic, entryCount);
    for(i = 0; i < entryCount; i++)
    {
        if(dic[i].freequency > 1)            // find the number of vectors that have frequency > 1, which will be used for masking within dictionary
            viableDicSize++;
        freequencySum += dic[i].freequency;
    }

    for(i = 0; i < viableDicSize; i++)
        dic[i].IsinDic = 1;

    maskabilityWithinDictionary(dic, viableDicSize);    // masking inside dictionary 

    int indexSize, updatedCount = 0, dictionarySize = 0, compressedSize = 0;
    for(i = 0; i < entryCount; i++)
    {
        if(dic[i].IsinDic)
            updatedCount++;
    }

    int oldIndexBits = ceilLog2(viableDicSize);  //before masking
    int newIndexBits = ceilLog2(updatedCount);   // after efficient masking
  
    if(newIndexBits < oldIndexBits)        // accordingly update the indexSize and dictSize
    {
        indexSize      = newIndexBits;
        dictionarySize = 32 * updatedCount;
    }
    else
    {
        for(i = 0; i < viableDicSize; i++)
            dic[i].IsinDic = 1;
        indexSize      = oldIndexBits;
        dictionarySize = 32 * viableDicSize;
        updatedCount   = viableDicSize;
    }

    for(i = 0; i < entryCount; i++)
    {
        if(dic[i].IsinDic)
            compressedSize += dic[i].freequency * (1 + 2 + indexSize);
    }

    maskability(dic, viableDicSize - 1, entryCount - 1);

    for(i = 0; i < entryCount; i++)
    {
        if(!dic[i].IsinDic && dic[i].maskable)
        {
            int encBits = maskedEncodingBits(dic[i].maskCount, indexSize);
            if(encBits < 33)
                compressedSize += encBits * dic[i].freequency;
            else
                compressedSize += 33 * dic[i].freequency;
        }
    }

    optimizeUnmasked(dic, entryCount, &updatedCount, &indexSize, &dictionarySize, &compressedSize);

    for(i = 0; i < entryCount; i++)
    {
        if(!dic[i].IsinDic && dic[i].maskable == 0)
        {
            compressedSize += 33 * dic[i].freequency;
        }
    }

    int headerBits = 4 + indexSize;
    printf("\n=========== Total Compressed Size: %d, Total (with Dict %d + Header %d): %d, Actual Original Bits: %d, Compression ratio: %0.2f ==============\n",
        compressedSize, dictionarySize, headerBits, compressedSize + dictionarySize + headerBits, count,
        (float)(compressedSize + dictionarySize + headerBits) / count);

    // Save the exact compressed bitstream into encoded/<filename>
    make_dir("encoded");
    char outPath[256];
    const char *base = filename;
    const char *sl = strrchr(filename, '/');
    const char *bs = strrchr(filename, '\\');
    if(sl && sl >= bs) base = sl + 1;
    else if(bs) base = bs + 1;
    snprintf(outPath, sizeof(outPath), "encoded/%s", base);

    FILE *outFp = fopen(outPath, "w");
    if(!outFp) { perror("Error creating encoded file\n"); return 1; }

    int totalBitsWritten = 0;

    // 0. Minimal Header: 4 bits for indexSize, indexSize bits for (updatedCount - 1)
    writeBits(outFp, (unsigned int)indexSize, 4);
    if(indexSize > 0)
        writeBits(outFp, (unsigned int)(updatedCount - 1), indexSize);
    totalBitsWritten += headerBits;

    // 1. Active Dictionary Table (32 * updatedCount bits)
    static int activeIdx[DIC_ENTRY];
    int curActive = 0;
    for(i = 0; i < entryCount; i++)
    {
        if(dic[i].IsinDic)
        {
            activeIdx[i] = curActive++;
            fputs(dic[i].str, outFp);
            totalBitsWritten += 32;
        }
        else
            activeIdx[i] = -1;
    }

    // 2. Encode vectors in original stream order
    for(int v = 0; v < totalVectors; v++)
    {
        int pos = search(dic, stream[v], entryCount);

        if(dic[pos].IsinDic)
        {
            fputc('0', outFp);
            fputs("00", outFp);
            writeBits(outFp, (unsigned int)activeIdx[pos], indexSize);
            totalBitsWritten += 1 + 2 + indexSize;
        }
        else if(dic[pos].maskable && maskedEncodingBits(dic[pos].maskCount, indexSize) < 33)
        {
            int encBits = maskedEncodingBits(dic[pos].maskCount, indexSize);
            fputc('0', outFp);
            if(dic[pos].maskCount == 1) fputs("01", outFp);
            else fputs("10", outFp);

            char *baseStr = dic[dic[pos].maskIndex].str;
            char *origStr = dic[pos].str;

            if(dic[pos].maskCount == 1)
            {
                int b, diffByte = 0;
                for(b = 0; b < 4; b++)
                    if(strncmp(&origStr[b * 8], &baseStr[b * 8], 8) != 0) {
                        diffByte = b; break;
                    }

                writeBits(outFp, (unsigned int)diffByte, positionBits(1));
                for(b = 0; b < 8; b++) fputc(origStr[diffByte * 8 + b], outFp);
                writeBits(outFp, (unsigned int)activeIdx[dic[pos].maskIndex], indexSize);
            }
            else
            {
                int b, diffs[2], dCount = 0;
                for(b = 0; b < 4; b++)
                    if(strncmp(&origStr[b * 8], &baseStr[b * 8], 8) != 0)
                        if(dCount < 2) diffs[dCount++] = b;

                int pairIdx = 0, p;
                for(p = 0; p < 6; p++)
                    if(pairTable[p][0] == diffs[0] && pairTable[p][1] == diffs[1])
                    {
                        pairIdx = p; break;
                    }

                writeBits(outFp, (unsigned int)pairIdx, positionBits(2));
                for(b = 0; b < 8; b++) fputc(origStr[diffs[0] * 8 + b], outFp);
                for(b = 0; b < 8; b++) fputc(origStr[diffs[1] * 8 + b], outFp);
                writeBits(outFp, (unsigned int)activeIdx[dic[pos].maskIndex], indexSize);
            }
            totalBitsWritten += encBits;
        }
        else
        {
            fputc('1', outFp);
            fputs(dic[pos].str, outFp);
            totalBitsWritten += 33;
        }
    }

    fclose(outFp);
    printf("Exact compressed bits written to file: %d (No extra characters)\n", totalBitsWritten);
    printf("Compressed bitstream saved to: %s\n", outPath);
    return 0;
}
