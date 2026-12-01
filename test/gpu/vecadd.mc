__global__ void vecadd(int a[], int b[], int c[], int n) {
  int i = threadIdx.x;
  if (i < n) {
    c[i] = a[i] + b[i];
  }
}