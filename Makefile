
CC = gcc
LD = ld
ASM = nasm
OBJCOPY = objcopy
QEMU = qemu-system-i386 -no-reboot -d int,cpu_reset -D qemu.log
QEMU_SERIAL ?= stdio

BUILD_DIR = build

CFLAGS = -m32 \
         -ffreestanding \
         -fno-pie \
         -fno-stack-protector \
         -fno-builtin \
         -nostdlib \
         -Wall -Wextra \
         -Iinclude \
         -Iinclude/lib \
         -Iinclude/kernel \
         -Iinclude/kernel/utils \
         -Iinclude/kernel/boot \
         -Iinclude/kernel/memory \
         -Iinclude/kernel/process \
         -Iinclude/kernel/gdt \
         -Iinclude/user \
         -Iinclude/kernel/loader \
         -Iinclude/kernel/syscall \
         -Iinclude/kernel/fs \
         -Ikernel \
         -MMD -MP \
         -c

LDFLAGS = -m elf_i386 \
          -T linker/linker.ld

BOOT_SRC = bootloader/stage1.asm

ASM_OBJ = \
    $(BUILD_DIR)/bootloader/stub.o \
    $(BUILD_DIR)/kernel/arch/x86/interrupts/idt_asm.o \
    $(BUILD_DIR)/kernel/arch/x86/timer/irq0_stub.asm.o \
    $(BUILD_DIR)/kernel/process/context_switch_asm.o \
    $(BUILD_DIR)/kernel/process/process_start_asm.o \
    $(BUILD_DIR)/kernel/arch/x86/interrupts/syscall_asm.o \
    $(BUILD_DIR)/user/user_elf.o \
    $(BUILD_DIR)/user/programs_elf.o

C_OBJ = \
    $(BUILD_DIR)/kernel/core/kernel.o \
    $(BUILD_DIR)/kernel/arch/x86/interrupts/idt.o \
    $(BUILD_DIR)/kernel/arch/x86/fw_cfg.o \
    $(BUILD_DIR)/kernel/lib/print.o \
    $(BUILD_DIR)/kernel/arch/x86/memory/heap/heap.o \
    $(BUILD_DIR)/kernel/arch/x86/timer/pit.o \
    $(BUILD_DIR)/kernel/arch/x86/memory/pmm/pmm.o \
    $(BUILD_DIR)/kernel/arch/x86/memory/paging/paging.o \
    $(BUILD_DIR)/kernel/arch/x86/memory/vmm/vmm.o \
    $(BUILD_DIR)/kernel/lib/memset.o \
    $(BUILD_DIR)/kernel/arch/x86/memory/address_space.o \
    $(BUILD_DIR)/kernel/process/process.o \
    $(BUILD_DIR)/kernel/process/scheduler.o \
    $(BUILD_DIR)/kernel/process/yastra.o \
    $(BUILD_DIR)/kernel/gdt/tss.o \
    $(BUILD_DIR)/kernel/syscall/syscall.o \
    $(BUILD_DIR)/kernel/fs/vfs/vfs.o \
    $(BUILD_DIR)/kernel/fs/block.o \
    $(BUILD_DIR)/kernel/fs/disk.o \
    $(BUILD_DIR)/kernel/fs/ramfs/ramfs.o \
    $(BUILD_DIR)/kernel/module/module.o \
    $(BUILD_DIR)/kernel/loader/elf.o \
    $(BUILD_DIR)/kernel/core/module.o \
    $(BUILD_DIR)/kernel/loader/elf_module.o \
    $(BUILD_DIR)/kernel/core/symbols.o

DEPFILES = $(C_OBJ:.o=.d)

BOOT_BIN = $(BUILD_DIR)/boot.bin
STAGE2_BIN = $(BUILD_DIR)/stage2.bin
KERNEL_ELF = $(BUILD_DIR)/kernel.elf
KERNEL_BIN = $(BUILD_DIR)/kernel.bin
USER_ELF = $(BUILD_DIR)/user.elf
USER_OBJ = \
    $(BUILD_DIR)/user/init.o \
    $(BUILD_DIR)/user/shell.o \
    $(BUILD_DIR)/user/commands.o
USER_DEMO_OBJ = $(BUILD_DIR)/user/demo.o
USER_WORKER_OBJ = $(BUILD_DIR)/user/worker.o
USER_DEMO = $(BUILD_DIR)/demo.elf
USER_WORKER = $(BUILD_DIR)/worker.elf
USER_DEPFILES = $(USER_OBJ:.o=.d) $(USER_DEMO_OBJ:.o=.d) $(USER_WORKER_OBJ:.o=.d)
KERNEL_SECTORS = $(BUILD_DIR)/kernel_sectors.inc
DISK_IMG = $(BUILD_DIR)/disk.img
SERIAL_MODULE = $(BUILD_DIR)/modules/serial.ko
ATA_MODULE = $(BUILD_DIR)/modules/ata.ko
STORAGE_IMAGE ?= $(BUILD_DIR)/storage.img

USER_ELF_OBJ = $(BUILD_DIR)/user/user_elf.o

.PHONY: all run modules clean user FORCE
all: $(DISK_IMG)

FORCE:

$(KERNEL_SECTORS): FORCE $(KERNEL_BIN)
	@sectors=$$(( ($$(stat -c%s $(KERNEL_BIN)) + 511) / 512 )); \
	echo "KERNEL_SECTORS equ $$sectors" > $@



# Stage 1

$(BOOT_BIN): $(BOOT_SRC)
	mkdir -p $(@D)
	$(ASM) -f bin $< -o $@

# Assembly

$(BUILD_DIR)/bootloader/stub.o: bootloader/stub.asm
	mkdir -p $(@D)
	$(ASM) -f elf32 $< -o $@

$(BUILD_DIR)/kernel/arch/x86/interrupts/idt_asm.o: kernel/arch/x86/interrupts/idt.asm
	mkdir -p $(@D)
	$(ASM) -f elf32 $< -o $@

$(BUILD_DIR)/kernel/arch/x86/timer/irq0_stub.asm.o: kernel/arch/x86/timer/irq0_stub.asm
	mkdir -p $(@D)
	$(ASM) -f elf32 $< -o $@

$(BUILD_DIR)/kernel/process/context_switch_asm.o: kernel/process/context_switch.asm
	mkdir -p $(@D)
	$(ASM) -f elf32 $< -o $@

$(BUILD_DIR)/kernel/process/process_start_asm.o: kernel/process/process_start.asm
	mkdir -p $(@D)
	$(ASM) -f elf32 $< -o $@

$(USER_ELF_OBJ): $(USER_ELF)
	mkdir -p $(@D)
	cd $(BUILD_DIR) && ld -m elf_i386 -r -b binary user.elf -o user/user_elf.o

$(BUILD_DIR)/user/programs_elf.o: $(USER_DEMO) $(USER_WORKER)
	mkdir -p $(@D)
	cd $(BUILD_DIR) && $(LD) -m elf_i386 -r -b binary demo.elf worker.elf -o user/programs_elf.o

$(BUILD_DIR)/kernel/arch/x86/interrupts/syscall_asm.o: kernel/arch/x86/interrupts/syscall_asm.asm
	mkdir -p $(@D)
	$(ASM) -f elf32 $< -o $@



# C sources

$(BUILD_DIR)/kernel/%.o: kernel/%.c
	mkdir -p $(@D)
	$(CC) $(CFLAGS) $< -o $@

# Kernel ELF

$(KERNEL_ELF): $(ASM_OBJ) $(C_OBJ) linker/linker.ld
	mkdir -p $(@D)
	$(LD) $(LDFLAGS) -o $@ $(ASM_OBJ) $(C_OBJ)

# Kernel binary

$(KERNEL_BIN): $(KERNEL_ELF)
	$(OBJCOPY) -O binary $< $@

# Stage 2

$(STAGE2_BIN): bootloader/stage2.asm $(KERNEL_SECTORS)
	mkdir -p $(@D)
	$(ASM) -f bin -I$(BUILD_DIR)/ $< -o $@

# Disk image

$(DISK_IMG): $(BOOT_BIN) $(STAGE2_BIN) $(KERNEL_BIN)
	@sectors=$$(( ($$(stat -c%s $(KERNEL_BIN)) + 511) / 512 )); \
	truncate -s $$(( (5 + sectors) * 512 )) $@
	dd if=$(BOOT_BIN) of=$@ bs=512 seek=0 conv=notrunc
	dd if=$(STAGE2_BIN) of=$@ bs=512 seek=1 conv=notrunc
	dd if=$(KERNEL_BIN) of=$@ bs=512 seek=5 conv=notrunc

# Run

run: $(DISK_IMG) $(SERIAL_MODULE) $(ATA_MODULE) $(STORAGE_IMAGE)
	$(QEMU) -drive format=raw,if=ide,index=0,file=$(DISK_IMG) \
	        -drive format=raw,if=ide,index=1,file=$(STORAGE_IMAGE) -serial $(QEMU_SERIAL) \
	        -fw_cfg name=opt/yastra/serial,file=$(SERIAL_MODULE) \
	        -fw_cfg name=opt/yastra/ata,file=$(ATA_MODULE)

# The module is built separately and provided to QEMU at boot.

$(BUILD_DIR)/modules/%.ko: modules/%.c
	mkdir -p $(@D)
	$(CC) $(CFLAGS) -mno-sse -mno-mmx -msoft-float \
	      -fno-asynchronous-unwind-tables -fno-unwind-tables $< -o $@

modules: $(SERIAL_MODULE) $(ATA_MODULE)

$(BUILD_DIR)/storage/demo: $(USER_DEMO)
	mkdir -p $(@D)
	cp $< $@

$(BUILD_DIR)/storage.img: storage/readme.txt $(BUILD_DIR)/storage/demo
	tar --format=ustar -cf $@ -C storage readme.txt -C $(abspath $(BUILD_DIR)/storage) demo

# Clean

clean:
	rm -rf $(BUILD_DIR)

-include $(DEPFILES) $(USER_DEPFILES) $(SERIAL_MODULE:.ko=.d) $(ATA_MODULE:.ko=.d)

# User program

USER_CFLAGS = -m32 -ffreestanding -fno-pie -fno-stack-protector -fno-builtin \
              -Iuser/include -Iinclude -MMD -MP -Wall -Wextra

$(BUILD_DIR)/user/%.o: user/%.c
	mkdir -p $(@D)
	$(CC) $(USER_CFLAGS) -c $< -o $@

$(USER_WORKER_OBJ): user/demo.c
	mkdir -p $(@D)
	$(CC) $(USER_CFLAGS) -DYASTRA_WORKER -c $< -o $@

$(USER_DEMO): $(USER_DEMO_OBJ) linker/user.ld
	$(LD) -m elf_i386 -T linker/user.ld -o $@ $(USER_DEMO_OBJ)

$(USER_WORKER): $(USER_WORKER_OBJ) linker/user.ld
	$(LD) -m elf_i386 -T linker/user.ld -o $@ $(USER_WORKER_OBJ)

$(USER_ELF): $(USER_OBJ) linker/user.ld
	mkdir -p $(@D)
	$(LD) -m elf_i386 -T linker/user.ld -o $@ $(USER_OBJ)

user: $(USER_ELF) $(USER_DEMO) $(USER_WORKER)


# Host filesystem tests

HOST_CC = gcc
HOST_CFLAGS = -std=c11 -Wall -Wextra \
              -Iinclude \
              -Iinclude/kernel \
              -Iinclude/kernel/utils

FS_TEST = $(BUILD_DIR)/host/fs_test

$(FS_TEST): tests/host/fs_test.c \
            kernel/fs/vfs/vfs.c \
            kernel/fs/ramfs/ramfs.c
	mkdir -p $(@D)
	$(HOST_CC) $(HOST_CFLAGS) $^ -o $@

.PHONY: test
test: $(FS_TEST)
	./$(FS_TEST)
