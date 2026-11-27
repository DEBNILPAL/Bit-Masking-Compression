//For 8bit masks!!
#include <stdio.h>
#include <string.h>
#include <math.h>
#define DIC_ENTRY 8400

typedef struct
{
    int freequency;
    char str[33];
    int IsinDic;// to flag is in dictionary?
    int maskable;// to flag whether the vector is 8-bit maskable within twice?
    int maskCount;
    int maskIndex;// to be masked with which index of dictionary?
}Dictionary;

int ceilLog2(int n)
{
    if (n <= 1) return 0; // log2(1) = 0; undefined for <= 0
    int count = 0;
    n--; // Subtract 1 to handle exact powers of 2 properly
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

void maskabilityWithinDictionary(Dictionary dic[], int n)
{
    int i, j, k, x, firstIndex, lastIndex, misMatch;
    for(i = n - 1; i > 0; i--)
    {
        //printf("\nChecking %d dictionary entry against ", i + 1);
        for(j = 0; j < n; j++)
        {
            firstIndex = lastIndex = -1;
            misMatch = 0;
            if((j == i) || dic[j].IsinDic == 0)
                continue;
            //printf("%d entry\n", j + 1);
            for(k = 0; k < 32; k++)
            {
                if(dic[i].str[k] != dic[j].str[k] && misMatch == 0)
                {
                    firstIndex = lastIndex = k;
                    misMatch++;
                }
                else
                    lastIndex = k;
            }
            if(firstIndex == -1 && lastIndex == -1)
                printf("Error\n");
            if(lastIndex - firstIndex + 1 <= 16)
            {
                dic[i].maskable = 1;
                dic[i].maskCount = (lastIndex - firstIndex + 8) / 8;
                dic[i].IsinDic = 0;
                dic[i].maskIndex = j; //can be masked using which dictionary index?
                break;
            }
        }
    }
}

void maskability(Dictionary dic[], int low, int high)
{
    int i, j, k, x, firstIndex, lastIndex, misMatch;
    for(i = high; i >= low; i--)
    {
        //printf("\nChecking %d dictionary entry against ", i + 1);
        for(j = 0; j <= low; j++)
        {
            firstIndex = lastIndex = -1;
            misMatch = 0;
            if(dic[j].IsinDic == 0)
                continue;
            //printf("%d entry\n", j + 1);
            for(k = 0; k < 32; k++)
            {
                if(dic[i].str[k] != dic[j].str[k] && misMatch == 0)
                {
                    firstIndex = lastIndex = k;
                    misMatch++;
                }
                else
                    lastIndex = k;
            }
            if(firstIndex == -1 && lastIndex == -1)
                printf("Error\n");
            if(lastIndex - firstIndex + 1 <= 16)
            {
                dic[i].maskable = 1;
                dic[i].maskCount = (lastIndex - firstIndex + 8) / 8;
                dic[i].IsinDic = 0;
                dic[i].maskIndex = j; //can be masked using which dictionary index?
                break;
            }
        }
    }
}


int main()
{
    FILE *filePointer;
    int ch, count = 0, i, entryCount = 0, freequencySum = 0; // Use 'int' instead of 'char' to properly detect EOF
    Dictionary dic[DIC_ENTRY];
    char pattern[33];

    for(i = 0; i < DIC_ENTRY; i++)
    {
        dic[i].freequency = 0;
        dic[i].maskable = 0;
        dic[i].maskCount = 0;
        dic[i].IsinDic = 0;
        dic[i].maskIndex = -1;
    }


    // 1. Open the file in read mode ("r")
    //filePointer = fopen("adpcm_de.bits", "r");
    //filePointer = fopen("adpcm_en.bits", "r");
    //filePointer = fopen("pegwit.bits", "r");
    filePointer = fopen("mpeg2enc.bits", "r");



    // 2. Check if the file opened successfully
    if (filePointer == NULL)
    {
        perror("Error opening file\n");
        return 1;
    }

    // 3. Read and print characters one by one until EOF is reached
    while(1)
    {
        for(i = 0; i < 32; i++)
        {
            ch = fgetc(filePointer);
            pattern[i] = ch;
            count++;
            if(ch == EOF)
                break;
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
        //putchar(ch); // Alternatively: printf("%c", ch);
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
        {
            //printf("%d\t%s\t%d\n", i + 1, dic[i].str, dic[i].freequency);
            updatedCount++;
        }
    }
    if(updatedCount & (updatedCount - 1) != 0) // if it is not reducing enough entries!!
    {
        printf("Masking within Dictionary is not profitable!!\n");
        for(i = 0; i < viableDicSize; i++)
            dic[i].IsinDic = 1;
        indexSize = ceilLog2(viableDicSize);
        //dictionarySize += (32 + indexSize) * viableDicSize;
        dictionarySize = 32 * viableDicSize;
    }
    else
    {
        indexSize = ceilLog2(updatedCount);
        //dictionarySize += (32 + indexSize) * updatedCount;
        dictionarySize = 32 * updatedCount;
    }
    printf("\n*** Updated Dictionary Table ***\n");
    for(i = 0; i < entryCount; i++)
    {
        if(dic[i].IsinDic)
        {
            printf("%d\t%s\t%d\n", i + 1, dic[i].str, dic[i].freequency);
            compressedSize += dic[i].freequency * (1 + 2 + indexSize); //total compressed bits for the vectors present in the dictionary table!! 1 bit for compressed/not  2 bit for counting no. of masks used <-- Header info.!!
            //updatedCount++;
        }
    }
    printf("**** Dictionary size: %d, Compressed dictionary entries total: %d ****\n", dictionarySize, compressedSize);

    maskability(dic, viableDicSize - 1, entryCount - 1);
    printf("\n*** can be masked ***\n");
    for(i = 0; i < entryCount; i++)
    {
        if(!dic[i].IsinDic && dic[i].maskable)
        {
                printf("%d\t%s\t%d\t%d\tMasked using:%d\n", i + 1, dic[i].str, dic[i].freequency, dic[i].maskCount, dic[i].maskIndex + 1);
                if(dic[i].maskCount == 1)
                    compressedSize += (1 + 2 + 2 + 8 + indexSize);
                else if(dic[i].maskCount == 2)
                    compressedSize += (1 + 2 + 3 + 16 + indexSize);
        }
    }
    printf("\n********* Added with masked entries, Compressed Size: %d **********\n", compressedSize);

    printf("\n=== can not be masked ===\n");
    for(i = 0; i < entryCount; i++)
    {
        if(!dic[i].IsinDic && dic[i].maskable == 0)
        {
            printf("%d\t%s\t%d\n", i + 1, dic[i].str, dic[i].freequency);
            compressedSize += 32 + 1;
        }
    }
    printf("\n=========== Total Compressed Size: %d, Total(compressed + dictionary(%d)): %d, Compression ratio: %0.2f ==============\n", compressedSize, dictionarySize, compressedSize + dictionarySize, (float) (compressedSize + dictionarySize) / count);
    return 0;
}
