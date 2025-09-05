/* writer */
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
            for (int i = 0; i < photo->height; i++)
            {
                if (photo->image_pixels[i] != nullptr)
                {
                    for (int j = 0; j < photo->width; j++)
                    {
                        delete[] photo->image_pixels[i][j];
                    }
                    delete[] photo->image_pixels[i];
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
        cout << "usage: ./writer <path-to-original-image> <path-to-transformed-image>\n\n";
        exit(EXIT_FAILURE);
    }

    const auto start1{std::chrono::steady_clock::now()};
    struct image_t *II = read_ppm_file(argv[1]);
    const auto end1{std::chrono::steady_clock::now()};
    int Content = (II->width * 3) + 1;

    const std::chrono::duration<double> elapsed_seconds1{end1 - start1};
    std::cout << "Read image: " << elapsed_seconds1.count() << " seconds\n";

    
    const char *SHMN = "/smoothened_data";
    int SHMFD = shm_open(SHMN, O_CREAT | O_RDWR, 0666);
    if (SHMFD == -1)
    {
        perror("shm_open");
        return 1;
    }

    size_t size = Content * sizeof(int);
    if (ftruncate(SHMFD, size) == -1)
    {
        perror("ftruncate");
        return 1;
    }

    void *SHM = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, SHMFD, 0);
    if (SHM == MAP_FAILED)
    {
        perror("mmap");
        return 1;
    }

   
    sem_t *E1 = sem_open("/sem_empty1", O_CREAT, 0666, 1);
    sem_t *F1 = sem_open("/sem_full1", O_CREAT, 0666, 0);
    sem_t *L1 = sem_open("/sem_lock1", O_CREAT, 0666, 1);

    if (E1 == SEM_FAILED || F1 == SEM_FAILED || L1 == SEM_FAILED)
    {
        perror("sem_open");
        return 1;
    }

    const auto start2{std::chrono::steady_clock::now()};
    for (int iter = 0; iter < 1000; iter++)
    {
        struct image_t *SI = new struct image_t;
        SI->height = II->height;
        SI->width = II->width;
        SI->image_pixels = new uint8_t **[SI->height];
        for (int i = 0; i < SI->height; i++)
        {
            SI->image_pixels[i] = new uint8_t *[SI->width];
            for (int j = 0; j < SI->width; j++)
            {
                SI->image_pixels[i][j] = new uint8_t[3];
            }
        }

        
        for (int i = 0; i < SI->height; i++)
        {
            int batch[Content];
            int r = 0;
            int sum = 0;

        
            for (int j = 0; j < SI->width; j++)
            {
                for (int k = 0; k < 3; k++)
                {
                    int temp = 0;
                    int m, n;
                    int value = 0;
                    for (int r = -1; r < 2; r++)
                    {
                        for (int s = -1; s < 2; s++)
                        {
                            m = i + r;
                            n = j + s;
                            if (m < 0 || n < 0 || m >= SI->height || n >= SI->width)
                            {
                                temp = 0;
                            }
                            else
                            {
                                temp = II->image_pixels[m][n][k];
                            }
                            value += temp;
                        }
                    }
                    SI->image_pixels[i][j][k] = value / 9;
                    batch[r] = SI->image_pixels[i][j][k];
                    sum += SI->image_pixels[i][j][k];
                    r++;
                }
            }
            batch[Content - 1] = sum ;

            
            sem_wait(E1);
            sem_wait(L1);

            
            memcpy(SHM, batch, Content * sizeof(int));
            sem_post(L1);
            sem_post(F1);
          
        }
        free_image(SI);
    }
    const auto end2{std::chrono::steady_clock::now()};
    const std::chrono::duration<double> elapsed2{end2 - start2};
    std::cout << "Smoothen image: " << elapsed2.count() << " seconds\n";
    

    free_image(II);

    sem_close(E1);
    sem_close(F1);
    sem_close(L1);

    munmap(SHM, size);
    close(SHMFD);

    return 0;
}
