#include "Sort.h"

#include "memctl.h"

void swap(int* a, int* b) {
    int temp = *a;
    *a = *b;
    *b = temp;
}

void bubbleSort(int* arr, int len) {
    for (int i = 0; i < len; i++)
        for (int j = 1; j < len - i; j++)
            if (arr[j - 1] > arr[j]) swap(&arr[j - 1], &arr[j]);
}

//选择排序
void selectSort(int* arr, int len) {
    int temp, index;
    for (int i = 0; i < len; i++) {
        temp = arr[i];
        index = i;
        for (int j = i + 1; j < len; j++) {
            if (arr[j] < temp) {
                temp = arr[j];
                index = j;
            }
        }
        if (index == i) continue;
        swap(&arr[i], &arr[index]);
    }
}

//插入排序
void insertSort(int* arr, int len) {
    for (int i = 0; i < len; i++) {
        for (int j = i; j > 0; j--) {
            if (arr[j] < arr[j - 1]) swap(&arr[j], &arr[j - 1]);
            else break;
        }
    }
}

//希尔排序
void shellSort(int* arr, int len) {
    int step = len;
    do {
        step = step / 3 + 1;
        for (int i = 0; i < step; i++) {
            for (int j = i; j < len; j += step) {
                for (int k = j; k > i; k -= step) {
                    if (arr[k] < arr[k - step]) swap(&arr[k], &arr[k - step]);
                    else break;
                }
            }
        }
    }
    while (step > 1);
}

//快速排序
void quickSort(int* arr, int start, int end) {
    //递归最重要的就是设置退出条件，如下
    if (start >= end) return;
    int i = start;
    int j = end;
    int temp = arr[i];
    while (i < j) {
        while (i < j) {
            if (arr[j] < temp) {
                swap(&arr[j], &arr[i]);
                break;
            }
            j--;
        }

        while (i < j) {
            if (arr[i] > temp) {
                swap(&arr[j], &arr[i]);
                break;
            }
            i++;
        }
    }
    quickSort(arr, start, i - 1);
    quickSort(arr, i + 1, end);
}

//归并排序
void mergeSort(int* arr, int start, int end) {
    if (start >= end) return;
    int i = start;
    int mid = (start + end) / 2;
    int j = mid + 1;
    mergeSort(arr, i, mid);
    mergeSort(arr, j, end);

    int* temp = (int*)ram_alloc((unsigned int)(end - start + 1) * sizeof(int));
    int index = 0;
    while (i <= mid && j <= end) {
        if (arr[i] <= arr[j]) temp[index++] = arr[i++];
        else temp[index++] = arr[j++];
    }
    while (i <= mid) temp[index++] = arr[i++];
    while (j <= end) temp[index++] = arr[j++];

    for (int k = start; k <= end; k++) arr[k] = temp[k - start];
    ram_free(temp);
}

//堆排序
void adjust(int* arr, int len, int index) {
    int max = index;
    int left = 2 * index + 1; //左孩子
    int right = 2 * index + 2; //右孩子
    if (left < len && arr[left] > arr[max]) max = left;
    if (right < len && arr[right] > arr[max]) max = right;
    if (max != index) {
        swap(&arr[index], &arr[max]);
        adjust(arr, len, max);
    }
}

void heapSort(int* arr, int len) {
    for (int i = len / 2 - 1; i >= 0; i--) adjust(arr, len, i);
    swap(&arr[0], &arr[len - 1]);
    for (int j = len - 1; j > 0; j--) {
        adjust(arr, j, 0);
        swap(&arr[0], &arr[j - 1]);
    }
}


void sort(int* arr, int len, eSortType sortType) {
    switch (sortType) {
        case Bubble: bubbleSort(arr, len); break;
        case Selection: selectSort(arr, len); break;
        case Insertion: insertSort(arr, len); break;
        case Shell: shellSort(arr, len); break;
        case Quick: quickSort(arr, 0, len - 1); break;
        case Merge: mergeSort(arr, 0, len - 1); break;
        case Heap: heapSort(arr, len); break;
        default: break;
    }
}
