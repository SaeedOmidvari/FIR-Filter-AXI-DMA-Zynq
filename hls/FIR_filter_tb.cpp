#include <stdio.h>
#include <stdlib.h>
#include "FIR_filter.h"

void FIR_sw(FIR_Dtype input[SAMPLES], FIR_Dtype output[SAMPLES])
{
    int shift_reg[no_of_taps] = {0};

    for (int sample = 0; sample < SAMPLES; sample++)
    {
        int acc = 0;

        for (int i = no_of_taps - 1; i >= 1; i--)
        {
            shift_reg[i] = shift_reg[i - 1];
            acc += shift_reg[i] * fir_coef[i];
        }

        acc += input[sample] * fir_coef[0];
        shift_reg[0] = input[sample];

        output[sample] = acc;
    }
}

int main()
{
    hls::stream<axis_data> fir_input;
    hls::stream<axis_data> fir_output;

    FIR_Dtype input_data[SAMPLES];
    FIR_Dtype output_sw[SAMPLES];
    FIR_Dtype output_hw[SAMPLES];

    axis_data temp;

    // Generate input data
    for (int i = 0; i < SAMPLES; i++)
    {
        input_data[i] = i % RANGE;
    }

    // Write input data to AXI stream
    for (int i = 0; i < SAMPLES; i++)
    {
        temp.data = input_data[i];

        if (i == SAMPLES - 1)
            temp.last = 1;
        else
            temp.last = 0;

        fir_input.write(temp);
    }

    // Software reference model
    FIR_sw(input_data, output_sw);

#ifdef solution1
    FIR(fir_input, fir_output);
#endif

#ifdef solution2
    FIR_Symm(fir_input, fir_output);
#endif

#ifdef solution3
    FIR_Serial(fir_input, fir_output);
#endif

    // Read output from AXI stream
    for (int i = 0; i < SAMPLES; i++)
    {
        temp = fir_output.read();
        output_hw[i] = temp.data;
    }

    // Compare hardware and software outputs
    int error_count = 0;

    for (int i = 0; i < SAMPLES; i++)
    {
        if (output_hw[i] != output_sw[i])
        {
            printf("Mismatch at sample %d: HW = %d, SW = %d\n",
                   i, output_hw[i], output_sw[i]);
            error_count++;
        }
    }

    if (error_count == 0)
    {
        printf("Test Passed: Hardware output matches software output.\n");
        return 0;
    }
    else
    {
        printf("Test Failed: %d mismatches found.\n", error_count);
        return 1;
    }
}
