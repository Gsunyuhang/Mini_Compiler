__global__ void reduce(int A[], int B[], int C[], int N) {
  __shared__ int As[64];
  __shared__ int Bs[64];

  int t = threadIdx.x;
  int k = 0;
  int sum = 0;

  while (k < N) {
    As[t] = A[k];
    Bs[t] = B[k];
    __syncthreads();
    sum = sum + As[t] * Bs[t];
    __syncthreads();
    k = k + 1;
  }

  C[t] = sum;
}