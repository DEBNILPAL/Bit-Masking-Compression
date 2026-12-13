// decoder.c
// Standalone decoder: reads ONLY encoded/<filename>,
// decodes the header, active dictionary, and vector stream,
// and regenerates the original bitstream into decoded/<filename>.
#define main encoder_main
#include "encoder.c"
#undef main

unsigned int readBits(FILE *fp, int width)
{
    unsigned int val = 0;
    for(int i = 0; i < width; i++)
    {
        int ch = fgetc(fp);
        val = (val << 1) | (ch == '1' ? 1 : 0);
    }
    return val;
}

int main(int argc, char *argv[])
{
    const char *encodedPath = "encoded/adpcm_de.bits";
    //const char *encodedPath = "encoded/adpcm_en.bits";
    //const char *encodedPath = "encoded/gsm_to.bits";
    //const char *encodedPath = "encoded/gsm_un.bits";
    //const char *encodedPath = "encoded/mpeg2dec.bits";
    //const char *encodedPath = "encoded/mpeg2enc.bits";
    //const char *encodedPath = "encoded/pegwit.bits";
    //const char *encodedPath = "encoded/cjpeg.bits";
    //const char *encodedPath = "encoded/djpeg.bits";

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

    // 1. Read minimal header: 4-bit indexSize + indexSize-bit (updatedCount - 1)
    int indexSize    = (int)readBits(inFp, 4);
    int updatedCount = (indexSize == 0) ? 1 : (int)readBits(inFp, indexSize) + 1;

    // 2. Read active dictionary table (updatedCount * 32 bits)
    static char activeDict[DIC_ENTRY][33];
    for(int i = 0; i < updatedCount; i++)
    {
        for(int b = 0; b < 32; b++)
            activeDict[i][b] = fgetc(inFp);
        activeDict[i][32] = '\0';
    }

    // 3. Decode vector stream sequentially until EOF
    char reconstructed[33];
    reconstructed[32] = '\0';
    int totalVectors = 0;
    int flag;

    while((flag = fgetc(inFp)) != EOF)
    {
        if(flag == '1')
        {
            // Raw 32-bit vector
            for(int b = 0; b < 32; b++)
                reconstructed[b] = fgetc(inFp);
        }
        else
        {
            // Dictionary-referenced vector: read 2-bit maskCount
            int maskCount = (int)readBits(inFp, 2);
            if(maskCount == 0)
            {
                // Exact match: 0 + 00 + index
                int idx = (int)readBits(inFp, indexSize);
                strcpy(reconstructed, activeDict[idx]);
            }
            else if(maskCount == 1)
            {
                // 1-byte mask: 0 + 01 + 2-bit pos + 8-bit byte + index
                int diffByte = (int)readBits(inFp, positionBits(1));
                char newByte[8];
                for(int b = 0; b < 8; b++) newByte[b] = fgetc(inFp);
                int idx = (int)readBits(inFp, indexSize);

                strcpy(reconstructed, activeDict[idx]);
                for(int b = 0; b < 8; b++)
                    reconstructed[diffByte * 8 + b] = newByte[b];
            }
            else
            {
                // 2-byte mask: 0 + 10 + 3-bit pairIdx + 16-bit bytes + index
                int pairIdx = (int)readBits(inFp, positionBits(2));
                int b1 = pairTable[pairIdx][0];
                int b2 = pairTable[pairIdx][1];
                char byte1[8], byte2[8];
                for(int b = 0; b < 8; b++) byte1[b] = fgetc(inFp);
                for(int b = 0; b < 8; b++) byte2[b] = fgetc(inFp);
                int idx = (int)readBits(inFp, indexSize);

                strcpy(reconstructed, activeDict[idx]);
                for(int b = 0; b < 8; b++) reconstructed[b1 * 8 + b] = byte1[b];
                for(int b = 0; b < 8; b++) reconstructed[b2 * 8 + b] = byte2[b];
            }
        }
        fputs(reconstructed, outFp);
        totalVectors++;
    }

    fclose(inFp);
    fclose(outFp);

    printf("Regenerated %d vectors (%d bits) successfully into: %s\n",
        totalVectors, totalVectors * 32, outPath);
    return 0;
}
