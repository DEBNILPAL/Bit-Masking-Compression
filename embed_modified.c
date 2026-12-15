// embed_modified.c
#include <stdio.h>
#include <string.h>
#include <math.h>
#define DIC_ENTRY 8400     //20000

typedef struct
{
    int freequency;
    char str[33];
    int IsinDic;      // to flag is in dictionary?
    int maskable;     // to flag whether the vector is 8-bit maskable within twice?
    int maskCount;    // D: number of differing 8-bit byte groups (0, 1, or 2)
    int maskIndex;    // to be masked with which index of dictionary?
    int maskFirst;    // D: first bit position that differs (for reporting purpose)
    int maskLast;     // D: last bit position that differs (for reporting purpose)
} Dictionary;

int ceilLog2(int n)
{
    if (n <= 1) return 0;    // log2(1) = 0; undefined for <= 0
    int count = 0;
    n--;                     // Subtract 1 to handle exact powers of 2 properly
    while (n > 0)
    {
        n >>= 1;
        count++;
    }
    return count;
}

int search(Dictionary dic[], char pattern[], int n)
{
    int i;
    for(i = 0; i < n; i++)
    {
        if(strcmp(dic[i].str, pattern) == 0)
            return i;
    }
    return -1;
}

void sort(Dictionary dic[], int n)
{
    int i, j;
    for(i = 0; i < n; i++)
    {
        for(j = 0; j < n - i - 1; j++)
        {
            if(dic[j].freequency < dic[j + 1].freequency)
            {
                Dictionary temp;
                temp = dic[j];
                dic[j] = dic[j + 1];
                dic[j + 1] = temp;
            }
        }
    }
}

/*  Basically it considers that as there are 32/8 = 4 bytes (or, we can say 4 groups of 1 bytes)
    (byte 0 = chars[0..7], byte 1 = chars[8..15], etc.)
*/
int countDifferingBytes(char *a, char *b)
{
    int byteGroup, bit, differs, count = 0;
    for(byteGroup = 0; byteGroup < 4; byteGroup++)
    {
        differs = 0;
        for(bit = 0; bit < 8; bit++)
        {
            if(a[byteGroup * 8 + bit] != b[byteGroup * 8 + bit])
            {
                differs = 1;
                break;
            }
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

/*
Total bits for a masked encoding.
 = 1 (compressed flag) + 2 (mask count field) + positionBits(c) + 8*c (mask data) + indexSize
*/
 int maskedEncodingBits(int maskCount, int indexSize)
{
    return 1 + 2 + positionBits(maskCount) + 8 * maskCount + indexSize;
}

void maskabilityWithinDictionary(Dictionary dic[], int n)
{
    int i, j, k;
    int diffBytes, bestDiff, bestJ;
    int firstIndex, lastIndex;

    for(i = n - 1; i > 0; i--)
    {
        bestDiff = 5;  
        bestJ    = -1;

        for(j = 0; j < n; j++)
        {
            if((j == i) || dic[j].IsinDic == 0)
                continue;

            // count differing byte groups
            diffBytes = countDifferingBytes(dic[i].str, dic[j].str);
            if(diffBytes > 0 && diffBytes <= 2 && diffBytes < bestDiff)
            {
                bestDiff = diffBytes;
                bestJ    = j;
            }
        }

        if(bestJ != -1)
        {
            // correctly find firstIndex and lastIndex
            firstIndex = -1;
            lastIndex  = -1;
            for(k = 0; k < 32; k++)
            {
                if(dic[i].str[k] != dic[bestJ].str[k])
                {
                    if(firstIndex == -1) firstIndex = k;
                    lastIndex = k;  // only updated on MISMATCH, not every iteration
                }
            }

            dic[i].maskable  = 1;
            dic[i].maskCount = bestDiff;  // byte count, not window/8
            dic[i].IsinDic   = 0;
            dic[i].maskIndex = bestJ;
            dic[i].maskFirst = firstIndex;  
            dic[i].maskLast  = lastIndex;   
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
                    lastIndex = k;  // only updated on MISMATCH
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

int main(int argc, char *argv[])
{
    FILE *filePointer;
    int ch, count = 0, i, entryCount = 0, freequencySum = 0;
    Dictionary dic[DIC_ENTRY];
    char pattern[33];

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
    
    // 1. Open the file in read mode ("r")
    //const char *filename = "MIPS/adpcm_de.bits";
    //const char *filename = "MIPS/adpcm_en.bits";      // DIC_ENTRY = 1000
    //const char *filename = "MIPS/gsm_to.bits";        // DIC_ENTRY = 4400
    //const char *filename = "MIPS/gsm_un.bits";        // DIC_ENTRY = 4400
    //const char *filename = "MIPS/mpeg2dec.bits";      // DIC_ENTRY = 5500
    //const char *filename = "MIPS/mpeg2enc.bits";      // DIC_ENTRY = 7500
    //const char *filename = "MIPS/pegwit.bits";        // DIC_ENTRY = 4000
    //const char *filename = "MIPS/cjpeg.bits";         // DIC_ENTRY = 7000
    //const char *filename = "MIPS/djpeg.bits";         // DIC_ENTRY = 8400
    
    const char *filename = "SPARC/adpcm_de.bits";
    //const char *filename = "SPARC/adpcm_en.bits";      // DIC_ENTRY = 1000
    //const char *filename = "SPARC/gsm_to.bits";        // DIC_ENTRY = 4400
    //const char *filename = "SPARC/gsm_un.bits";        // DIC_ENTRY = 4400
    //const char *filename = "SPARC/mpeg2dec.bits";      // DIC_ENTRY = 5500
    //const char *filename = "SPARC/mpeg2enc.bits";      // DIC_ENTRY = 7500
    //const char *filename = "SPARC/pegwit.bits";        // DIC_ENTRY = 4000
    //const char *filename = "SPARC/cjpeg.bits";         // DIC_ENTRY = 7000
    //const char *filename = "SPARC/djpeg.bits";         // DIC_ENTRY = 8400
    
    if(argc > 1)
        filename = argv[1];

    filePointer = fopen(filename, "r");
    

    // 2. Check if the file opened successfully
    if (filePointer == NULL)
    {
        perror("Error opening file\n");
        return 1;
    }

    // 3. Read and print characters one by one until EOF is reached
    while(1)
    {
        /*
        for(i = 0; i < 32; i++)
        {
            ch = fgetc(filePointer);
            pattern[i] = ch;
            count++;                  // end of line check howar agei count increase hocche - wrong!!
            if(ch == EOF)
                break;
        }
        */

        for(i = 0; i < 32; i++)
        {
            ch = fgetc(filePointer);
            if(ch == EOF)
                break;
            pattern[i] = ch;
            count++; // only increment for valid characters!
        }
        if(ch == EOF)
            break;
        pattern[i] = '\0';
        
        printf("Pattern: %s\n", pattern);
        int pos = search(dic, pattern, entryCount);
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
            return 0;
        }
    }
    // 4. Close the file to release system resources
    fclose(filePointer);

    int viableDicSize = 0;
    printf("\n\n\n\nNo, of bits: %d and No. 32 bit vector: %d\n", count, entryCount);
    sort(dic, entryCount);
    printf("--- Dictionary Table ---\n");
    for(i = 0; i < entryCount; i++)
    {
        printf("%d\t%s\t%d\n", i + 1, dic[i].str, dic[i].freequency);
        if(dic[i].freequency > 1)
            viableDicSize++;
        freequencySum += dic[i].freequency;
    }
    printf("------------ Total entries: %d, Viable Size: %d-------------\n", freequencySum, viableDicSize);

    for(i = 0; i < viableDicSize; i++)
        dic[i].IsinDic = 1;

    maskabilityWithinDictionary(dic, viableDicSize);

    int indexSize, updatedCount = 0, dictionarySize = 0, compressedSize = 0;
    for(i = 0; i < entryCount; i++)
    {
        if(dic[i].IsinDic)
            updatedCount++;
    }

    int oldIndexBits  = ceilLog2(viableDicSize);
    int newIndexBits  = ceilLog2(updatedCount);

    if(newIndexBits < oldIndexBits)
    {
        
        printf("Masking within Dictionary is profitable! Dict: %d -> %d (index bits: %d -> %d)\n",
            viableDicSize, updatedCount, oldIndexBits, newIndexBits);
        indexSize     = newIndexBits;
        dictionarySize = 32 * updatedCount;
    }
    else
    {
        // masking did not reduce index bits — not profitable, restore
        printf("Masking within Dictionary is not profitable (index bits unchanged at %d)!!\n", oldIndexBits);
        for(i = 0; i < viableDicSize; i++)
            dic[i].IsinDic = 1;
        indexSize      = oldIndexBits;
        dictionarySize = 32 * viableDicSize;
    }

    printf("\n*** Updated Dictionary Table ***\n");
    for(i = 0; i < entryCount; i++)
    {
        if(dic[i].IsinDic)
        {
            printf("%d\t%s\t%d\n", i + 1, dic[i].str, dic[i].freequency);
            compressedSize += dic[i].freequency * (1 + 2 + indexSize);
        }
    }
    printf("**** Dictionary size: %d, Compressed dictionary entries total: %d ****\n", dictionarySize, compressedSize);

    maskability(dic, viableDicSize - 1, entryCount - 1);

    printf("\n*** can be masked ***\n");
    for(i = 0; i < entryCount; i++)
    {
        if(!dic[i].IsinDic && dic[i].maskable)
        {
            int encBits = maskedEncodingBits(dic[i].maskCount, indexSize);
            printf("%d\t%s\t%d\t%d\tMasked using:%d\tWindow:[%d,%d]\tEncBits:%d\n",
                i + 1, dic[i].str, dic[i].freequency,
                dic[i].maskCount, dic[i].maskIndex + 1,
                dic[i].maskFirst, dic[i].maskLast, encBits);

            if(encBits < 33)
                compressedSize += encBits;
            //else
            //{
            //    compressedSize += 32 + 1;
            //    printf("   (mask not profitable, encoding as raw)\n");
            //}
        }
    }
    printf("\n********* Added with masked entries, Compressed Size: %d **********\n", compressedSize);

    // --- Optimization for unmasked vectors ---
    // Check if any unmasked vector can be added to the dictionary to mask other unmasked vectors profitably
    printf("\n=== Checking internal maskability of unmasked vectors ===\n");
    while(1)
    {
        int bestCand = -1;     // store the index of the best candidate for adding to the dictionary
        int maxGain = 0;       // it helps to track the highest net bit savings (>0) found in this round.
        int nextIndexBits = ceilLog2(updatedCount + 1); // calculates what the dictionary index bit-width will become if 1 new entry in added
        
        /** 
        Example: If updatedCount = 21, nextIndexBits = ceilLog2(22) = 5 (same as indexSize = 5).
        If updatedCount = 32, nextIndexBits = ceilLog2(33) = 6 (grows by 1 bit!).
        **/

        for(i = 0; i < entryCount; i++)  //Iterates through all unique vectors i and filters to only unmasked vectors (IsinDic == 0 and maskable == 0).
        {
            // jegulo dictionary te nai and maskable na , segulo send hobe (32bits+1bit)=33bits , we check that oi unmasked vectors dictionary te dhukiye masking kora jay kina jate total bits decrease hoy.
            
            if(!dic[i].IsinDic && dic[i].maskable == 0)
            {
                // Cost delta for adding dic[i] to dictionary
                // Before: dic[i].freequency * 33 raw bits
                // After:  32 (dict table) + dic[i].freequency * (1 + 2 + nextIndexBits)
                int selfCostBefore = dic[i].freequency * 33;
                int selfCostAfter  = 32 + dic[i].freequency * (1 + 2 + nextIndexBits);
                /*
                1) 32: One-time cost to store dic[i].str (32 bits) in the dictionary table.
                2) dic[i].freequency * (1 + 2 + nextIndexBits): Stream cost for each occurrence of dic[i]: 
                        1 bit: flag '0' (compressed / dictionary-referenced) 
                        2 bits: mask count "00" (exact match, 0 masks)
                        nextIndexBits bits: its dictionary index
                */
                int gain = selfCostBefore - selfCostAfter;
                /*
                Numerical Example (freequency = 1, nextIndexBits = 5):
                selfCostBefore = 1 * 33 = 33 bits
                selfCostAfter = 32 + 1 * (1 + 2 + 5) = 40 bits
                gain = 33 - 40 = -7 bits (costs 7 extra bits upfront, which must be recovered by masking other vectors).
                */

                // Penalty if indexSize grows (every existing dictionary/masked occurrence pays +1 bit)
                /*
                shob existing dictionary hit (dic[k].IsinDic) and every already-masked entry (dic[k].maskable)
                akta dictionary index carry korche, now if 300 existing vectors are already using 5-bit indices
                , so if ota 32->33 hoye gelo (dur to add a vector), then it triggers 300 existing vectors to pay +1 bit each, 
                which is a penalty of 300 bits.
                */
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

                // Check other unmasked vectors that could be masked using dic[i]
                /*
                main concept:
                # Loops over every other unmasked vector j (j != i).
                # Calls countDifferingBytes(dic[j].str, dic[i].str) to see if j differs from candidate i in 1 or 2 byte groups (diff > 0 && diff <= 2).
                # Computes enc = maskedEncodingBits(diff, nextIndexBits) --
                With nextIndexBits = 5: diff = 1 
                → 1 + 2 + 2 + 8 + 5 = 18 bits; 
                diff = 2 
                → 1 + 2 + 3 + 16 + 5 = 27 bits.

                # If enc < 33, masking j saves (33 - enc) bits per occurrence, which is added to gain.
                Example (nextIndexBits = 5, freequency = 1):
                       -- Candidate i starts at gain = -7.
                       -- If i masks two 2-byte vectors (enc = 27 each): each saves 33 - 27 = 6 bits 
                       → gain = -7 + 6 + 6 = +5 bits (profitable!).
                */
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
            // Enter bestCand into dictionary
            dic[bestCand].IsinDic  = 1;
            dic[bestCand].maskable = 0;
            updatedCount++;

            // If indexSize grew, adds +1 bit to compressedSize for every previously accounted dictionary/masked occurrence (k != bestCand), then updates indexSize.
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

            printf("Profitable! Added unmasked entry %d to Dictionary (Net Gain: %d bits)\n", bestCand + 1, maxGain);

            // Mask all matching unmasked vectors using bestCand
            /*
            shob unmaksed entries j , jeta 'bestCand' diye mask kora jabe, segulo maskable = 1, maskCount = diff, maskIndex = bestCand, maskFirst/Last = first/last differing bit positions.

            Because dic[bestCand].IsinDic is now 1 and each masked dic[j].maskable is now 1, none of them are reconsidered in the next while(1) round or in the final unmasked loop.
            */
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
                            printf("   -> Masked unmasked entry %d using %d (EncBits: %d)\n", j + 1, bestCand + 1, enc);
                        }
                    }
                }
            }
        }
        else
        {
            break; // No more profitable candidates
        }
    }


    /*
    Any entry still having !dic[i].IsinDic && dic[i].maskable == 0 cannot be compressed profitably, so it is printed and charged 32 + 1 = 33 raw bits in compressedSize.
    */
    printf("\n=== can not be masked ===\n");
    for(i = 0; i < entryCount; i++)
    {
        if(!dic[i].IsinDic && dic[i].maskable == 0)
        {
            printf("%d\t%s\t%d\n", i + 1, dic[i].str, dic[i].freequency);
            compressedSize += 32 + 1;
        }
    }
    printf("\n=========== Total Compressed Size: %d, Total (with Dict Size %d): %d, Actual Original Bits: %d, Compression ratio: %0.2f ==============\n",
        compressedSize, dictionarySize, compressedSize + dictionarySize, count,
        (float)(compressedSize + dictionarySize) / count);
    return 0;
}
