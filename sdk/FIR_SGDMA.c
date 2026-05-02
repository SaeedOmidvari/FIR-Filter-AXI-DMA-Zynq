#include <stdio.h>
#include <stdlib.h>
#include "xaxidma.h"
#include "xparameters.h"
#include "platform.h"
#include <xtime_l.h> // Timer for execution time calculations

#define EXPT 3 // Number of experiments i.e. number of packets of data to be processed
#define FIR_Dtype int // FIR filter input and output data type
#define SAMPLES 512 // Input data packet size
#define no_of_taps 51 // Filter length fixed as per HLS IP
#define RANGE 15 // Input range

// Buffer descriptor location in DDR memory
#define MEM_BASE_ADDR      0x01000000
#define TX_BD_SPACE_BASE   (MEM_BASE_ADDR)
#define TX_BD_SPACE_HIGH   (MEM_BASE_ADDR + 0x00000FFF)
#define RX_BD_SPACE_BASE   (MEM_BASE_ADDR + 0x00001000)
#define RX_BD_SPACE_HIGH   (MEM_BASE_ADDR + 0x00001FFF)

// Processed data output location in DDR memory
#define RX_BUFFER_BASE     (MEM_BASE_ADDR + 0x00030000)
#define RX_BUFFER_HIGH     (MEM_BASE_ADDR + 0x0003FFFF)

static int SGDMA_RxSetup(XAxiDma * AxiDmaInstPtr);
static int SGDMA_TxSetup(XAxiDma * AxiDmaInstPtr);

float time_processor;
float time_DMA_FIR;

// Fixed Filter coefficients as per HLS IP
const int fir_coef[51] = {
    5,7,4,12,2,8,9,3,20,7,14,12,3,7,14,12,3,6,1,10,
    5,8,2,8,3,1,3,8,2,8,5,10,1,6,3,12,14,7,3,12,
    14,7,20,3,9,8,2,12,4,7,5
};

FIR_Dtype input_fir[EXPT][SAMPLES], output_fir_SW[EXPT][SAMPLES];
FIR_Dtype output_fir_HW1[EXPT][SAMPLES];
FIR_Dtype DMA_input[SAMPLES*EXPT];

int FIR_SGDMA(int choice)
{
    int status;
    int sample, expt;

    /////////////////////////////////////////////////////////////////////////////
    /// DMA Initialization and configuration
    /////////////////////////////////////////////////////////////////////////////

    XAxiDma AxiDMASg;          // DMA instance pointer
    XAxiDma_Config *DMA_confptrsg; // DMA configuration pointer

    // Copy the DMA information (received from hardware in xparameters.h file)
    if (choice == 1)
    {
        DMA_confptrsg = XAxiDma_LookupConfig(XPAR_AXI_DMA_SERIAL_DEVICE_ID);
    }
    else if (choice == 2)
    {
        DMA_confptrsg = XAxiDma_LookupConfig(XPAR_AXI_DMA_FIR_DEVICE_ID);
    }
    else if (choice == 3)
    {
        DMA_confptrsg = XAxiDma_LookupConfig(XPAR_AXI_DMA_SYMM_DEVICE_ID);
    }

    status = XAxiDma_CfgInitialize(&AxiDMASg, DMA_confptrsg);
    if (status != XST_SUCCESS)
    {
        printf("DMA SG Init Failed\t\n");
        return XST_FAILURE;
    }

    // Check DMA Mode
    if (!XAxiDma_HasSg(&AxiDMASg))
    {
        printf("Device configured as Simple mode \r\n");
        return XST_FAILURE;
    }

    /////////////////////////////////////////////////////////////////////////////

    ///////////////////////////////////////////////////////////////////////////////
    /// DMA MM2S channel and buffer descriptor setup
    ///////////////////////////////////////////////////////////////////////////////
    status = SGDMA_TxSetup(&AxiDMASg);
    if (status != XST_SUCCESS)
    {
        return XST_FAILURE;
    }

    ///////////////////////////////////////////////////////////////////////////////
    /// DMA S2MM channel and buffer descriptor setup
    ///////////////////////////////////////////////////////////////////////////////
    status = SGDMA_RxSetup(&AxiDMASg);
    if (status != XST_SUCCESS)
    {
        return XST_FAILURE;
    }

    ///////////////////////////////////////////////////////////////////////////////

    /// to store the time at which certain processes starts and ends
    XTime time_PS_start, time_PS_end;
    XTime time_PL_start, time_PL_end; // PL time calculations

    // Input generation and FIR filtering on ARM is only done when choice is 1.
    // This is done to avoid repetitive filtering on processor since
    // this function is called three times one for each FIR type
    if (choice == 1)
    {
        XTime seed_value;
        XTime_GetTime(&seed_value);
        srand(seed_value);

        // Generate test data
        for (expt = 0; expt < EXPT; expt++)
        {
            for (sample = 0; sample < SAMPLES; sample++)
            {
                input_fir[expt][sample] = rand() / (RAND_MAX / RANGE);
            }
        }

        /////////////////////////////////////////////////////////////////////////
        // FIR Filtering on PS
        /////////////////////////////////////////////////////////////////////////
        XTime_SetTime(0);
        XTime_GetTime(&time_PS_start); // Capture the timer value at the start

        // Call software benchmark function
        for (expt = 0; expt < EXPT; expt++)
        {
            FIR_benchmark(input_fir[expt], output_fir_SW[expt]);
        }

        XTime_GetTime(&time_PS_end); // Capture the timer value at the end

        time_processor = ((float)1.0 * (time_PS_end - time_PS_start) /
                         (COUNTS_PER_SECOND / 1000000));

        // time_processor = time_processor + cur_time;
        printf(" ---> Execution Time for FIR Filter on PS in Micro-Seconds : %f\t\n",
               time_processor);

        /////////////////////////////////////////////////////////////////////////
        // Generate DMA Input
        /////////////////////////////////////////////////////////////////////////
        int index = 0;

        for (expt = 0; expt < EXPT; expt++)
        {
            for (sample = 0; sample < SAMPLES; sample++)
            {
                DMA_input[index] = input_fir[expt][sample];
                index = index + 1;
            }
        }
    }
    /* Send a packet */
    XAxiDma_BdRing *TxRingPtr;
    XAxiDma_BdRing *RxRingPtr;
    XAxiDma_Bd *TxBdPtr, *TxBdPtr_cur, *RxBdPtr, *RxBdPtr_cur;

    ///////////////////////////////////////////////////////////////////////////////
    // Set up the descriptors for the S2MM channels and pass it to DMA
    ///////////////////////////////////////////////////////////////////////////////
    RxRingPtr = XAxiDma_GetRxRing(&AxiDMASg);

    /* Attach buffers to RxBD ring so we are ready to receive packets */
    /* In S2MM Channel, we will receive the data from IP. */
    /* We need to mention where to store such data and hence destination address */
    /* This needs to be done for all free descriptors */
    status = XAxiDma_BdRingAlloc(RxRingPtr, EXPT, &RxBdPtr);
    if (status != XST_SUCCESS) {
        printf("RX alloc BD failed %d\r\n", status);
        return XST_FAILURE;
    }

    // BdPtr contains information of all descriptors.
    UINTPTR RxBufferPtr;
    RxBufferPtr = RX_BUFFER_BASE; // first data buffer address
    RxBdPtr_cur = RxBdPtr;

    for (expt = 0; expt < EXPT; expt++)
    {
        // Update the buffer address field of the descriptor
        status = XAxiDma_BdSetBufAddr(RxBdPtr_cur, RxBufferPtr);
        if (status != XST_SUCCESS)
        {
            printf("Set buffer addr %x on BD %x failed %d\r\n",
                   (unsigned int)RxBufferPtr, (UINTPTR)RxBdPtr_cur, status);
            return XST_FAILURE;
        }

        // update buffer length field on control register of the descriptor
        status = XAxiDma_BdSetLength(RxBdPtr_cur,
                                    (sizeof(FIR_Dtype) * SAMPLES),
                                    RxRingPtr->MaxTransferLen);
        if (status != XST_SUCCESS)
        {
            printf("Rx set length %d on BD %x failed %d\r\n",
                   (sizeof(FIR_Dtype) * SAMPLES),
                   (UINTPTR)RxBdPtr_cur, status);
            return XST_FAILURE;
        }

        /* Receive BDs do not need to set anything for the control
         * The hardware will set the SOF/EOF bits per stream status
         */

        // Set SoF and EoF bits of control reg to zero
        XAxiDma_BdSetCtrl(RxBdPtr_cur, 0);

        // Not important
        XAxiDma_BdSetId(RxBdPtr_cur, RxBufferPtr);

        RxBufferPtr += (sizeof(FIR_Dtype) * SAMPLES);
        RxBdPtr_cur = (XAxiDma_Bd *)XAxiDma_BdRingNext(RxRingPtr, RxBdPtr_cur);
        }

        // Optional: Clear the receive buffer
        memset((void *)RX_BUFFER_BASE, 0,
               (sizeof(FIR_Dtype) * SAMPLES * EXPT));

        ///////////////////////////////////////////////////////////////////////////////
        // Set up the descriptors for the MM2S channels and pass it to DMA
        ///////////////////////////////////////////////////////////////////////////////
        TxRingPtr = XAxiDma_GetTxRing(&AxiDMASg);

        // In MM2S Channel, we will transfer the data to IP.
        // We need to mention where to store such data and hence destination address
        // This needs to be done for all descriptors (1 in this case)
        status = XAxiDma_BdRingAlloc(TxRingPtr, EXPT, &TxBdPtr);
        if (status != XST_SUCCESS) {
            return XST_FAILURE;
        }

        TxBdPtr_cur = TxBdPtr;
        UINTPTR BufAddr = (UINTPTR)DMA_input;

        for (expt = 0; expt < EXPT; expt++)
        {
            // Update the buffer address field of the descriptor
            status = XAxiDma_BdSetBufAddr(TxBdPtr_cur, (UINTPTR)BufAddr);
            if (status != XST_SUCCESS) {
                printf("Tx set buffer addr %x on BD %x failed %d\r\n",
                       (UINTPTR)BufAddr, (UINTPTR)TxBdPtr_cur, status);
                return XST_FAILURE;
            }

            // Update the buffer length field of the descriptor
            status = XAxiDma_BdSetLength(TxBdPtr_cur,
                                        (sizeof(FIR_Dtype) * SAMPLES),
                                        TxRingPtr->MaxTransferLen);
            if (status != XST_SUCCESS) {
                printf("Tx set length %d on BD %x failed %d\r\n",
                       (sizeof(FIR_Dtype) * SAMPLES),
                       (UINTPTR)TxBdPtr_cur, status);
                return XST_FAILURE;
            }

            u32 CrBits = 0;

            if (expt == 0)
            {
                CrBits |= XAXIDMA_BD_CTRL_TXSOF_MASK;
            }

            if (expt == (EXPT - 1))
            {
                CrBits |= XAXIDMA_BD_CTRL_TXEOF_MASK;
                // XAxiDma_BdSetCtrl(CurBdPtr, XAXIDMA_BD_CTRL_TXEOF_MASK);
            }
            XAxiDma_BdSetCtrl(TxBdPtr_cur, CrBits);

            XAxiDma_BdSetId(TxBdPtr_cur, BufAddr);

            BufAddr += (sizeof(FIR_Dtype) * SAMPLES);
            TxBdPtr_cur = (XAxiDma_Bd *)XAxiDma_BdRingNext(TxRingPtr, TxBdPtr_cur);
            }

            ///////////////////////////////////////////////////////////////////////////////

            int Txcount = 0;
            int Rxcount = 0;

            XTime_SetTime(0);
            XTime_GetTime(&time_PL_start); // Capture the timer value at the start

            // Pass these descriptors to DMA after verification
            status = XAxiDma_BdRingToHw(RxRingPtr, EXPT, RxBdPtr);
            if (status != XST_SUCCESS)
            {
                printf("RX submit hw failed %d\r\n", status);
                return XST_FAILURE;
            }

            // Pass these descriptors to DMA after verification
            status = XAxiDma_BdRingToHw(TxRingPtr, EXPT, TxBdPtr);
            if (status != XST_SUCCESS)
            {
                printf("tx hw failed %d\r\n", status);
                return XST_FAILURE;
            }

            ///////////////////////////////////////////////////////////////////////////////
            // Check the status of DMA
            ///////////////////////////////////////////////////////////////////////////////

            while (!(XAxiDma_BdRead(TxBdPtr_cur, XAXIDMA_BD_STS_OFFSET) & XAXIDMA_BD_STS_COMPLETE_MASK));
            while (!(XAxiDma_BdRead(RxBdPtr_cur, XAXIDMA_BD_STS_OFFSET) & XAXIDMA_BD_STS_COMPLETE_MASK));

            XTime_GetTime(&time_PL_end); // Capture the timer value at the end

            /* Receive the BDs from Hardware */
            while (Txcount < EXPT) {
                Txcount += XAxiDma_BdRingFromHw(TxRingPtr, EXPT, &TxBdPtr);
            }

            /* Wait until the TX transactions are done */
            while (Rxcount < EXPT) {
                Rxcount += XAxiDma_BdRingFromHw(RxRingPtr, EXPT, &RxBdPtr);
            }

            time_DMA_FIR = ((float)1.0 * (time_PL_end - time_PL_start) /
                           (COUNTS_PER_SECOND / 1000000));

            if (choice == 1)
            {
                printf(" ---> Execution Time for SG DMA based Serial FIR in PL in Micro-Seconds : %f\t\n",
                       time_DMA_FIR);
            }
            else if (choice == 2)
            {
                printf(" ---> Execution Time for SG DMA based Parallel FIR in PL in Micro-Seconds : %f\t\n",
                       time_DMA_FIR);
            }
            else if (choice == 3)
            {
                printf(" ---> Execution Time for SG DMA based Parallel Symmetric FIR in PL in Micro-Seconds : %f\t\n",
                       time_DMA_FIR);
            }

            int index = 0;
            FIR_Dtype *DMA_output1 = (FIR_Dtype *)RX_BUFFER_BASE;

            for (expt = 0; expt < EXPT; expt++)
            {
                for (sample = 0; sample < SAMPLES; sample++)
                {
                    output_fir_HW1[expt][sample] = DMA_output1[index];
                    index = index + 1;
                }
            }
            // Compare benchmark and hardware functions output
            // Receive stream output C from hardware function
            for (expt = 0; expt < EXPT; expt++)
            {
                for (sample = 0; sample < SAMPLES; sample++)
                {
                    float diff = abs(output_fir_HW1[expt][sample] -
                                     output_fir_SW[expt][sample]);

                    if (diff > 0.001)
                    {
                        printf("SG DMA based FIR Error at sample index %d\t\n", sample);
                        printf("Hardware output %d\r\n", output_fir_HW1[expt][sample]);
                        printf("Software output %d\r\n", output_fir_SW[expt][sample]);
                        break;
                    }
                }
            }

            /* Free all processed TX BDs for future transmission */
            status = XAxiDma_BdRingFree(TxRingPtr,
                                        Txcount,
                                        TxRingPtr->FirstBdAddr);

            if (status != XST_SUCCESS)
            {
                printf("Failed to free %d tx BDs %d\r\n",
                       Txcount, status);
                return XST_FAILURE;
            }
            /* Free all processed RX BDs for future transmission */
            status = XAxiDma_BdRingFree(RxRingPtr,
                                        Rxcount,
                                        RxRingPtr->FirstBdAddr);

            if (status != XST_SUCCESS)
            {
                printf("Failed to free %d rx BDs %d\r\n",
                       Rxcount, status);
                return XST_FAILURE;
            }

            ///////////////////////////////////////////////////////////////////////////////

	return 0;
}

int main()
{
    init_platform();

    printf("Total Number of Experiments: %d\t\n", EXPT);

    FIR_SGDMA(1); // FIR on PS and Serial FIR on PL
    FIR_SGDMA(2); // Parallel FIR on PL
    FIR_SGDMA(3); // Parallel Symmetric FIR on PL

    cleanup_platform();
    return 0;
}


void FIR_benchmark(FIR_Dtype fir_input[SAMPLES], FIR_Dtype fir_output_bm[SAMPLES])
{
    static FIR_Dtype shift_reg[no_of_taps];
    int acc;
    int i, sample;

    for (sample = 0; sample < SAMPLES; sample++)
    {
        acc = 0;

        for (i = no_of_taps - 1; i >= 0; i--)
        {
            if (i == 0)
            {
                acc += fir_input[sample] * fir_coef[0];
                shift_reg[0] = fir_input[sample];
            }
            else
            {
                shift_reg[i] = shift_reg[i - 1];
                acc += shift_reg[i] * fir_coef[i];
            }
        }

        fir_output_bm[sample] = acc;
    }
}

static int SGDMA_TxSetup(XAxiDma *AxiDmaInstPtr)
{
    XAxiDma_BdRing *TxRingPtr;
    XAxiDma_Bd BdTemplate;
    u32 BdCount;
    int status;

    TxRingPtr = XAxiDma_GetTxRing(AxiDmaInstPtr);

    XAxiDma_BdRingIntDisable(TxRingPtr, XAXIDMA_IRQ_ALL_MASK);

    //BdCount = XAxiDma_BdRingCntCalc(XAXIDMA_BD_MINIMUM_ALIGNMENT,TX_BD_SPACE_HIGH - TX_BD_SPACE_BASE + 1);
    BdCount = EXPT;

    status = XAxiDma_BdRingCreate(TxRingPtr,
                                  TX_BD_SPACE_BASE,
                                  TX_BD_SPACE_BASE,
                                  XAXIDMA_BD_MINIMUM_ALIGNMENT,
                                  BdCount);
    if (status != XST_SUCCESS)
    {
        printf("TX BD ring create failed\r\n");
        return XST_FAILURE;
    }

    XAxiDma_BdClear(&BdTemplate);

    status = XAxiDma_BdRingClone(TxRingPtr, &BdTemplate);
    if (status != XST_SUCCESS)
    {
        printf("TX BD ring clone failed\r\n");
        return XST_FAILURE;
    }

    status = XAxiDma_BdRingStart(TxRingPtr);
    if (status != XST_SUCCESS)
    {
        printf("TX BD ring start failed\r\n");
        return XST_FAILURE;
    }

    return XST_SUCCESS;
}


static int SGDMA_RxSetup(XAxiDma *AxiDmaInstPtr)
{
    XAxiDma_BdRing *RxRingPtr;
    XAxiDma_Bd BdTemplate;
    u32 BdCount;
    int status;

    RxRingPtr = XAxiDma_GetRxRing(AxiDmaInstPtr);

    XAxiDma_BdRingIntDisable(RxRingPtr, XAXIDMA_IRQ_ALL_MASK);

    //BdCount = XAxiDma_BdRingCntCalc(XAXIDMA_BD_MINIMUM_ALIGNMENT,RX_BD_SPACE_HIGH - RX_BD_SPACE_BASE + 1);
    BdCount = EXPT;

    status = XAxiDma_BdRingCreate(RxRingPtr,
                                  RX_BD_SPACE_BASE,
                                  RX_BD_SPACE_BASE,
                                  XAXIDMA_BD_MINIMUM_ALIGNMENT,
                                  BdCount);
    if (status != XST_SUCCESS)
    {
        printf("RX BD ring create failed\r\n");
        return XST_FAILURE;
    }

    XAxiDma_BdClear(&BdTemplate);

    status = XAxiDma_BdRingClone(RxRingPtr, &BdTemplate);
    if (status != XST_SUCCESS)
    {
        printf("RX BD ring clone failed\r\n");
        return XST_FAILURE;
    }

    status = XAxiDma_BdRingStart(RxRingPtr);
    if (status != XST_SUCCESS)
    {
        printf("RX BD ring start failed\r\n");
        return XST_FAILURE;
    }

    return XST_SUCCESS;
}
