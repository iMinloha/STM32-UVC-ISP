#ifndef ARMVISION_SORT_H
#define ARMVISION_SORT_H

// 排序算法
typedef enum {
    Bubble,         // 冒泡
    Selection,      // 选择排序
    Insertion,      // 插入排序
    Shell,          // 希尔排序
    Quick,          // 快速排序
    Merge,          // 归并
    Heap,         // 堆
} eSortType;

// 简单排序算法
void sort(int* arr, int len, eSortType sortType);

#endif //ARMVISION_SORT_H