# NPC · NJU Processor Core

NPC 是 Zixun Ya 在一生一芯（YSYX）工作台中实现的 32 位 RISC-V 教学处理器。内核使用 Verilog 编写，配套的 C++ 仿真器通过 Verilator 和 DPI-C 提供物理内存、串口、计时器和调试功能。

## 架构与处理器状态

| 项目 | 当前实现 |
| --- | --- |
| 微架构 | 单周期、非流水线数据通路。取指和数据读取通过 DPI-C 完成，PC、寄存器、CSR 和存储写回在时钟上升沿更新。 |
| ISA 与工具链 | 实现 32 位定长指令的整数子集。AbstractMachine 的 `riscv32e-npc` 目标使用 `-march=rv32e_zicsr -mabi=ilp32e`，RTL 实际实现了 `x0`–`x31` 共 32 个通用寄存器。 |
| 复位状态 | `PC = 0x80000000`，通用寄存器清零，`x0` 恒为零。`mstatus` 初始值为 `0x1800`，`mtvec`、`mepc` 和 `mcause` 初始值为零。 |
| 机器态陷入 | `ecall` 将当前 PC 写入 `mepc`，置 `mcause = 11` 并跳到 `mtvec`。`mret` 从 `mepc` 恢复 PC。 |
| 仿真结束 | `ebreak` 触发停机，取 `a0` 作为退出码。`a0 = 0` 时输出 `HIT GOOD TRAP`，其余值输出 `HIT BAD TRAP`。 |

```mermaid
flowchart LR
  WBU -->|PC| IFU
  IFU -->|指令| IDU
  IDU -->|寄存器编号和立即数| EXU
  WBU -->|寄存器操作数| EXU
  EXU -->|写回和下一条 PC| WBU
  EXU <-->|地址和数据| LSU
  EXU <-->|CSR 和陷入| CSR
  IFU -->|DPI-C 取指| PMEM[仿真内存和 MMIO]
  LSU <-->|DPI-C 读写| PMEM
```

- [`vsrc/top.v`](vsrc/top.v) 连接 [IFU](vsrc/IFU.v)、[IDU](vsrc/IDU.v)、[EXU](vsrc/EXU.v)、[LSU](vsrc/LSU.v)、[WBU](vsrc/WBU.v) 和 [CSR](vsrc/CSR.v)。WBU 保存通用寄存器和 PC。
- [`csrc/`](csrc/) 包含仿真入口、内存和 MMIO、简易调试器、执行跟踪及 NEMU DiffTest 接口。

### 指令与实现范围

| 类别 | 已实现的指令 |
| --- | --- |
| 整数运算 | `add`、`sub`、`addi`、`lui`、`auipc`、`slt`、`sltu`、`slti`、`sltiu` |
| 位运算与移位 | `and`、`or`、`xor`、`andi`、`ori`、`xori`、`sll`、`srl`、`sra`、`slli`、`srli`、`srai` |
| 分支与跳转 | `beq`、`bne`、`blt`、`bge`、`bltu`、`bgeu`、`jal`、`jalr` |
| 加载与存储 | `lb`、`lbu`、`lh`、`lhu`、`lw`、`sb`、`sh`、`sw` |
| 系统与 CSR | `ecall`、`ebreak`、`mret`、`csrrw`、`csrrs`、`csrrc` |

`mstatus`、`mtvec`、`mepc` 和 `mcause` 支持读写。CSR 还提供厂商和架构 ID 以及实验用周期计数寄存器。机器态陷入是简化实现，尚未覆盖完整的特权状态转换和中断。M/C 扩展、CSR 立即数指令和非对齐访存语义也尚未实现，遇到未知指令时仿真会报错停止。

### 内存与 MMIO

镜像以小端裸二进制加载到 128 MiB 仿真内存的起始位置，程序链接和入口地址为 `0x80000000`。内存与设备模型见 [`csrc/pmem.cpp`](csrc/pmem.cpp)。

| 地址 | 用途 |
| --- | --- |
| `0x80000000`–`0x87ffffff` | 程序与数据使用的仿真内存区间 |
| `0x10000000` | 串口输出，写入值的低 8 位输出到宿主标准输出 |
| `0x10000004` | 读取宿主时间戳，单位为秒 |
| `0x10000008` / `0x1000000c` | 读取 64 位微秒计时值的低 / 高 32 位，从首次读取开始计时 |

## 构建与运行

仿真需要 Linux 或 WSL、GNU Make、C++ 工具链、Verilator 和 GNU Readline 开发文件。构建还需要带 RISC-V 支持的 Capstone 5 头文件。以下流程使用 Verilator 5.050 验证。生成裸机镜像的示例使用 RISC-V GNU Binutils。

### 在 YSYX 工作台中运行

从已配置工作台的 `npc/` 目录运行。`IMG` 指向链接到 `0x80000000` 的裸二进制镜像。示例将工作台的课程提交钩子设为空。

```bash
make -C ../nemu/tools/capstone
make git_commit= run IMG=/绝对路径/program.bin
```

### 独立克隆后构建

将 `CAPSTONE_INCLUDE` 指向包含 `capstone/capstone.h` 的绝对目录。

```bash
git clone https://github.com/yanxun-SHARK/npc.git
cd npc

CAPSTONE_INCLUDE=/绝对路径/capstone/include
verilator --cc --exe --build -j 8 -Wall -Wno-fatal \
  --top-module top \
  -LDFLAGS '-lreadline -ldl' \
  -CFLAGS "-I$CAPSTONE_INCLUDE -I../csrc -I../obj_dir -O3" \
  vsrc/*.v csrc/*.cpp csrc/trace/*.cpp csrc/difftest/*.cpp
```

### 最小裸机测试

```bash
mkdir -p smoke
cat > smoke/smoke.S <<'ASM'
  .globl _start
_start:
  addi a0, zero, 0
  ebreak
ASM
riscv64-linux-gnu-as -march=rv32e -mabi=ilp32e -o smoke/smoke.o smoke/smoke.S
riscv64-linux-gnu-ld -m elf32lriscv -Ttext 0x80000000 -o smoke/smoke.elf smoke/smoke.o
riscv64-linux-gnu-objcopy -O binary smoke/smoke.elf smoke/smoke.bin
./obj_dir/Vtop smoke/smoke.bin
```

预期输出包含 `HIT GOOD TRAP at pc = 0x80000004`。本版本还在 WSL 中运行了 AbstractMachine 的 `hello`、`switch`、`movsx` 镜像，以及覆盖高位寄存器、内存读写、陷入返回和串口的裸机冒烟测试。

## 调试

- 默认启用批处理。注释掉 [`csrc/autoconf.h`](csrc/autoconf.h) 中的 `CONFIG_BATCH` 并重新构建后，可用 `c` 继续、`si [N]` 单步、`info r` 查看寄存器、`x N ADDR` 查看内存、`w EXPR` 设置监视点，以及 `info w` / `d N` 管理监视点。
- 指令和内存日志分别由 `CONFIG_ITRACE`、`CONFIG_MTRACE` 控制，默认关闭。启用日志前创建 `build/`，其中指令反汇编需要工作台路径下的 Capstone 共享库。
- `CONFIG_DIFFTEST` 默认关闭。启用时需要 `../nemu/build/riscv32-nemu-interpreter-so`，且参考模型的寄存器布局须与 NPC 一致。接口逐指令对比 32 个通用寄存器和 PC，设备 MMIO 访问走跳过参考执行的路径。
