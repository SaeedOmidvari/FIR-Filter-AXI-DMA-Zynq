# 🚀 FIR Filter Acceleration on Zynq using AXI SGDMA

## 📌 Overview

This project demonstrates high-performance FIR filter acceleration on a **Zynq-7000 SoC** by offloading computation from the ARM Processing System (PS) to the FPGA Programmable Logic (PL).

The design leverages:

* AXI Stream interfaces
* AXI Scatter-Gather DMA (SGDMA)
* Vivado HLS for hardware IP generation

The goal is to compare execution time between software and multiple hardware-optimized FIR implementations.

---

## 🧱 System Architecture

![Block Diagram](images/Block_Diagram.png)

The system consists of:

* Zynq Processing System (PS)
* AXI SmartConnect / Interconnect
* AXI DMA (SG mode)
* Multiple FIR IP cores (HLS-based)
* AXI Stream data paths

Data flow:
PS (DDR) → AXI DMA → FIR IP (PL) → AXI DMA → PS

---

## ⚙️ FIR Implementations

| Implementation | Location | Description                          |
| -------------- | -------- | ------------------------------------ |
| Software FIR   | PS       | Executed on ARM Cortex-A9            |
| Serial FIR     | PL       | Sequential MAC operations            |
| Parallel FIR   | PL       | Fully parallel MAC structure         |
| Symmetric FIR  | PL       | Optimized using coefficient symmetry |

---

## 📊 Performance Results

![UART Output](images/uart_output.png)

| Implementation     | Execution Time (µs) |
| ------------------ | ------------------- |
| PS (Software)      | 3914.62             |
| Serial FIR (PL)    | 310.10              |
| Parallel FIR (PL)  | 23.02               |
| Symmetric FIR (PL) | 23.25               |

### 🚀 Result

Hardware acceleration achieves **~170x speedup** compared to software execution.

---

## 🛠️ Tools & Technologies

* Vivado 2019.1
* Vivado HLS
* Xilinx SDK
* Zynq-7000 (Arty Z7-20)
* AXI DMA (Scatter-Gather)

---

## 📂 Repository Structure

```
FIR-Filter-AXI-DMA-Zynq/
├── hls/
│   ├── FIR_filter.cpp
│   ├── FIR_filter.h
│   └── FIR_filter_tb.cpp
├── images/
│   ├── Block_Diagram.png
│   └── uart_output.png
├── scripts/
│   └── create_project.tcl
├── sdk/
│   └── FIR_SGDMA.c
├── vivado/
│   ├── FIR_filter_SGDMA.xpr
│   └── FIR_filter_SGDMA_BD.bd
└── README.md
```

---

## 🔄 Recreate Vivado Project

To rebuild the project:

```
source scripts/create_project.tcl
```

---

## ▶️ How to Run

1. Open or recreate the Vivado project
2. Generate bitstream
3. Export hardware (include bitstream)
4. Open SDK / Vitis
5. Build `FIR_SGDMA.c`
6. Program FPGA
7. Run application
8. Check UART output

---

## 📈 Key Learnings

* FPGA acceleration using PL
* AXI DMA Scatter-Gather mode
* AXI Stream-based data movement
* FIR optimization with HLS
* PS vs PL performance comparison

---

## 👤 Author

**Saeed Omidvari**
Embedded Linux & FPGA Engineer
