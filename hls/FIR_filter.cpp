#include "FIR_filter.h"

// Consider the design of FIR filter which
// performs the convolution between input and
// Filter coefficient

#ifdef solution1

// Parallel FIR filter for symmetric as well as non-symmetric filter coefficients
// Filter coefficients are fixed as defined in header filter
// Filter order is also fixed

void FIR(hls::stream<axis_data> &fir_input,
         hls::stream<axis_data> &fir_output)
{
    // AXI Stream interface
    #pragma HLS INTERFACE ap_ctrl_none port=return
    #pragma HLS INTERFACE axis register both port=fir_input
    #pragma HLS INTERFACE axis register both port=fir_output

    FIR_Dtype local_fir_input[SAMPLES];
    FIR_Dtype local_fir_output[SAMPLES];
    axis_data local_data;

    int i, sample;

    // Receiving the input via stream interface
    Data_IN:
    for (sample = 0; sample < SAMPLES; sample++)
    {
        local_data = fir_input.read();
        local_fir_input[sample] = local_data.data;
    }

    // Shift register in FIR filter to remember past inputs
    // Partitioning is done to perform MAC operations in parallel
    static int shift_reg[no_of_taps];
    #pragma HLS ARRAY_PARTITION variable=shift_reg complete dim=1

    int acc;

    // FIR filter receives one input sample at a time
    // One output is produced for every input sample via multiple MAC operations
    // This for loop is pipelined so that all MAC and shift operations are done in parallel
    Data_SAMPLE:
    for (sample = 0; sample < SAMPLES; sample++)
    {
        #pragma HLS PIPELINE

        acc = 0;

        Shift_Accum_Loop:
        for (i = no_of_taps - 1; i >= 1; i--)
        {
            shift_reg[i] = shift_reg[i - 1];
            acc += shift_reg[i] * fir_coef[i];
        }

        // New input sample is taken inside the shift register
        acc += local_fir_input[sample] * fir_coef[0];
        shift_reg[0] = local_fir_input[sample];

        // Produce the output sample for the given input sample
        local_fir_output[sample] = acc;
    }
    // stream output data back
    Data_out:
    for (sample = 0; sample < SAMPLES; sample++)
    {
        #pragma HLS PIPELINE

        local_data.data = local_fir_output[sample];

        // generating the last signal and strobe signal
        if (sample == SAMPLES - 1)
            local_data.last = 1;
        else
            local_data.last = 0;

        fir_output.write(local_data);
    }
}

#endif

#ifdef solution2

// Parallel FIR filter for symmetric filter coefficients
// Filter coefficients are fixed as defined in header filter
// Filter order is also fixed

void FIR_Symm(hls::stream<axis_data> &fir_input,
              hls::stream<axis_data> &fir_output)
{
    // AXI Stream interface
    #pragma HLS INTERFACE ap_ctrl_none port=return
    #pragma HLS INTERFACE axis register both port=fir_input
    #pragma HLS INTERFACE axis register both port=fir_output

    FIR_Dtype local_fir_input[SAMPLES];
    FIR_Dtype local_fir_output[SAMPLES];
    axis_data local_data;

    int i, sample;

    // Receiving the input via stream interface
    Data_IN:
    for (sample = 0; sample < SAMPLES; sample++)
    {
        local_data = fir_input.read();
        local_fir_input[sample] = local_data.data;
    }

	// Shift register in FIR filter to remember past inputs
	// Partitioning is done to perform MAC operations in parallel
	static int shift_reg[no_of_taps];
	#pragma HLS ARRAY_PARTITION variable=shift_reg complete dim=1

	int acc;

	// FIR filter receives one input sample at a time
	// One output is produced for every input sample via multiple MAC operations
	// This for loop is pipelined so that all MAC and shift operations are done in parallel
	Data_SAMPLE:
	for (sample = 0; sample < SAMPLES; sample++)
	{
		#pragma HLS PIPELINE

		acc = 0;

		// Shift and MAC operations are separated since no. of iterations
		// are different due to symmetric coefficients
		Shift_Loop:
		for (i = no_of_taps - 1; i >= 1; i--)
		{
			shift_reg[i] = shift_reg[i - 1];
		}

		// New input sample is taken inside the shift register
		shift_reg[0] = local_fir_input[sample];
		// No of MAC operations are reduced by 2 due to semmetric coefficients
        // This results in resource savings but no change in execution time due to shift operation
        Accum_Loop:
        for (i = ((no_of_taps - 1) / 2) - 1; i >= 0; i--)
        {
            acc += (shift_reg[i] + shift_reg[no_of_taps - 1 - i]) * fir_coef[i];
        }

        acc += shift_reg[(no_of_taps - 1) / 2] * fir_coef[(no_of_taps - 1) / 2];

        // Produce the output sample for the given input sample
        local_fir_output[sample] = acc;
    }

    // stream output data back
    Data_out:
    for (sample = 0; sample < SAMPLES; sample++)
    {
        #pragma HLS PIPELINE

        local_data.data = local_fir_output[sample];

        // generating the last signal and strobe signal
        if (sample == SAMPLES - 1)
            local_data.last = 1;
        else
            local_data.last = 0;

        fir_output.write(local_data);
    }
}

#endif

#ifdef solution3

// Serial FIR filter for symmetric and non-symmetric filter coefficients
// One MAC operation is done at a time
// Filter coefficients are fixed as defined in header filter
// Filter order is also fixed

void FIR_Serial(hls::stream<axis_data> &fir_input,
                hls::stream<axis_data> &fir_output)
{
    // AXI Stream interface
    #pragma HLS INTERFACE ap_ctrl_none port=return
    #pragma HLS INTERFACE axis register both port=fir_input
    #pragma HLS INTERFACE axis register both port=fir_output

    FIR_Dtype local_fir_input[SAMPLES];
    FIR_Dtype local_fir_output[SAMPLES];
    axis_data local_data;

    int i, sample;

    // Receiving the input via stream interface
    Data_IN:
    for (sample = 0; sample < SAMPLES; sample++)
    {
        local_data = fir_input.read();
        local_fir_input[sample] = local_data.data;
    }

    // Shift register in FIR filter to remember past inputs
    // Partitioning is done to perform MAC operations in parallel
    static int shift_reg[no_of_taps];
    #pragma HLS ARRAY_PARTITION variable=shift_reg complete dim=1

    int acc;
    // FIR filter receives one input sample at a time
    // One output is produced for every input sample via sequential MAC operations
    Data_SAMPLE:
    for (sample = 0; sample < SAMPLES; sample++)
    {
        acc = 0;

        // This for loop is pipelined so that subsequent MAC and shift operations
        // can be initiated as early as possible
        Shift_Accum_Loop:
        for (i = no_of_taps - 1; i >= 1; i--)
        {
            #pragma HLS PIPELINE
            shift_reg[i] = shift_reg[i - 1];
            acc += shift_reg[i] * fir_coef[i];
        }

        // New input sample is taken inside the shift register
        acc += local_fir_input[sample] * fir_coef[0];
        shift_reg[0] = local_fir_input[sample];

        // Produce the output sample for the given input sample
        local_fir_output[sample] = acc;
    }

    // stream output data back
    Data_out:
    for (sample = 0; sample < SAMPLES; sample++)
    {
        #pragma HLS PIPELINE
        local_data.data = local_fir_output[sample];

        // generating the last signal and strobe signal
        if (sample == SAMPLES - 1)
            local_data.last = 1;
        else
            local_data.last = 0;

        fir_output.write(local_data);
    }
}
#endif
