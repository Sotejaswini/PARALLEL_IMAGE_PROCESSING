/* reader */
#include <stdio.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <semaphore.h>
#include <string.h>
#include <cstdio>
#include <iostream>
#include <cstdlib>
#include <cstring>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <fstream>
#include <chrono>
#include <signal.h>
#include <iostream>
#include <chrono>
#include "libppm.h"
#include <cstdint>

using namespace std;



void free_image(struct image_t *photo)
{
    if (photo != nullptr)
    {
        if (photo->image_pixels != nullptr)
        {
            for (int x = 0; x < photo->height; x++)
            {
                if (photo->image_pixels[x] != nullptr)
                {
                    for (int y = 0; y < photo->width; y++)
                    {
                        delete[] photo->image_pixels[x][y];
                    }
                    delete[] photo->image_pixels[x];
                }
            }
            delete[] photo->image_pixels;
        }
        delete photo;
    }
}





int main(int argc, char *argv[])
{
    if (argc != 3)
    {
        cout << "usage: ./reader1 <path-to-original-image> <path-to-transformed-image>\n\n";
        exit(EXIT_FAILURE);
    }

  
    struct image_t *II = read_ppm_file(argv[1]);
  
    int tempSize = (II->width * 3) + 1;

    
   
    const char *SharedM1 = "/smoothened_data";
    int SharedFM1 = shm_open(SharedM1, O_CREAT | O_RDWR, 0666);

    
    const char *SharedM2 = "/detail_data";
    int SharedFM2 = shm_open(SharedM2, O_CREAT | O_RDWR, 0666);

    if (SharedFM1 == -1 || SharedFM2 == -1)
    {
        perror("shm_open");
        return 1;
    }

    size_t Content = tempSize * sizeof(int);
    if (ftruncate(SharedFM1, Content) == -1 || ftruncate(SharedFM2, Content) == -1)
    {
        perror("ftruncate");
        return 1;
    }

    void *SHM1 = mmap(NULL,Content, PROT_READ | PROT_WRITE, MAP_SHARED,SharedFM1, 0);
    void *SHM2 = mmap(NULL,Content, PROT_READ | PROT_WRITE, MAP_SHARED, SharedFM2, 0);

    if (SHM1 == MAP_FAILED || SHM2 == MAP_FAILED)
    {
        perror("mmap");
        return 1;
    }

    
    sem_t *E1 = sem_open("/sem_empty1", O_CREAT, 0666, 1);
    sem_t *F1 = sem_open("/sem_full1", O_CREAT, 0666, 0);
    sem_t *L1 = sem_open("/sem_lock1", O_CREAT, 0666, 1);

    
    sem_t *E2 = sem_open("/sem_empty2", O_CREAT, 0666, 1);
    sem_t *F2 = sem_open("/sem_full2", O_CREAT, 0666, 0);
    sem_t *L2 = sem_open("/sem_lock2", O_CREAT, 0666, 1);

    if (E1 == SEM_FAILED || F1 == SEM_FAILED || L1 == SEM_FAILED ||
        E2 == SEM_FAILED || F2 == SEM_FAILED || L2 == SEM_FAILED)
    {
        perror("sem_open");
        return 1;
    }
    const auto start3{std::chrono::steady_clock::now()};
    for (int X = 0; X < 1000; X++)
    {
        struct image_t *DI = new struct image_t;
        DI->height = II->height;
        DI->width = II->width;
        DI->image_pixels = new uint8_t **[DI->height];
        for (int i = 0; i < DI->height; i++)
        {
            DI->image_pixels[i] = new uint8_t *[DI->width];
            for (int j = 0; j < DI->width; j++)
            {
                DI->image_pixels[i][j] = new uint8_t[3];
            }
        }

        
        for (int i = 0; i < DI->height; i++)
        {
            int smooth_buf[tempSize];
            int detail_buf[tempSize];
            int sum=0;
            int sum2=0;

          
            sem_wait(F1);
            sem_wait(L1);

            memcpy(smooth_buf, SHM1, tempSize * sizeof(int));

            sem_post(L1);
            sem_post(E1);
      
            for (int j = 0; j < DI->width; j++)
            {
                for (int k = 0; k < 3; k++)
                {
                    DI->image_pixels[i][j][k] = II->image_pixels[i][j][k] - smooth_buf[j * 3 + k];
                    sum+=smooth_buf[j*3+k];
                    detail_buf[j * 3 + k] = DI->image_pixels[i][j][k];
                    sum2+=DI->image_pixels[i][j][k];
                }
            }
            detail_buf[tempSize-1]=sum2;
            if(sum!=smooth_buf[tempSize-1])
            {
                cout<<"The smoothen data is corrupted"<<endl;
                exit(0);
            }
          
            sem_wait(E2);
            sem_wait(L2);

            memcpy(SHM2, detail_buf, tempSize * sizeof(int));

            sem_post(L2);
            sem_post(F2);
            
        }

        
        free_image(DI);
    }
    const auto end3{std::chrono::steady_clock::now()};
    const std::chrono::duration<double> elapsed3{end3 - start3};
    usleep(5);
    std::cout << "Find details: " << elapsed3.count() << " seconds\n";
    free_image(II);

    sem_close(E1);
    sem_close(F1);
    sem_close(L1);
    sem_close(E2);
    sem_close(F2);
    sem_close(L2);

    munmap(SHM1, Content);
    munmap(SHM2, Content);
    close(SharedFM1);
    close(SharedFM2);

    return 0;
}
