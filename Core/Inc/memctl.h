#ifndef H7OS_MEMCTL_H
#define H7OS_MEMCTL_H

#include "fmc.h"
#include "stdio.h"

#define LOGGER printf

// 定义内存管理算法
/***
 * @brief 内存拷贝
 * @param dest: destination address
 * @param src: source address
 * @param size: size of the memory block
 * */
void memoryCopy(void *dest, void *src, int size);

/***
 * @brief 内存设置
 * @param dest: destination address
 * @param val: value to set
 * @param size: size of the memory block
 * */
void memorySet(void *dest, char val, int size);

/***
 * @brief 内存比较
 * @param dest: destination address
 * @param src: source address
 * @param size: size of the memory block
 * @return 比较结果
 * */
int memoryCompare(void *dest, void *src, int size);

// 定义IO操作
#define     IO_U8                   *(__IO uint8_t*)        // 定义IO_U8为一个指向uint8_t的指针
#define     IO_U16                  *(__IO uint16_t*)       // 定义IO_U16为一个指向uint16_t的指针
#define     IO_U32                  *(__IO uint32_t*)       // 定义IO_U32为一个指向uint32_t的指针
#define     IO_U64                  *(__IO uint64_t*)       // 定义IO_U64为一个指向uint64_t的指针
#define     IO_VOID                 *(__IO void*)           // 定义IO_VOID为一个指向void的指针
#define     IO_STRUCT(Pointer)      *(__IO Pointer)         // 定义IO_STRUCT为一个指向结构体或函数的指针

#define KernelAlign          4 * 1024 * 1024                // 显存空间
#define USBAlign            4 * 1024 * 1024                // 显存空间
#define KernelMemSize        8 * 1024 * 1024                // 用户空间


#define USB_BUFFER		(SDRAM_BANK_ADDR + KernelAlign)

void MemControl_Init();
void* ram_alloc(uint32_t size);
void* ram_realloc(void* addr, uint32_t size);
void ram_free(void* addr);
int ram_check();
void ram_destroy();
void ram_align(size_t align, size_t bytes);

#endif
