// 16x16 分块矩阵乘法：C = A * B（都是 N x N 的 int 矩阵，按一维存储）
// 一个 block 算 C 的一个 16x16 块，block 内 256 个线程各算一个元素。
__global__ void matmul(int A[], int B[], int C[], int N) {
  __shared__ int As[256];
  __shared__ int Bs[256];

  int tid = threadIdx.x;
  int trow = tid / 16;
  int tcol = tid % 16;

  int nb = N / 16;
  int brow = blockIdx.x / nb;
  int bcol = blockIdx.x % nb;

  int sum = 0;
  int k = 0;
  while (k < N) {
    // 把 A 的一个竖条、B 的一个横条装进共享内存
    As[trow * 16 + tcol] = A[(brow * 16 + trow) * N + k + tcol];
    Bs[trow * 16 + tcol] = B[(k + trow) * N + bcol * 16 + tcol];
    __syncthreads();

    int kk = 0;
    while (kk < 16) {
      sum = sum + As[trow * 16 + kk] * Bs[kk * 16 + tcol];
      kk = kk + 1;
    }
    __syncthreads();

    k = k + 16;
  }

  C[(brow * 16 + trow) * N + bcol * 16 + tcol] = sum;
}