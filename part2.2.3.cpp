/* reader2*/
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
                    for (int j = 0; j < photo->width; j++)
                    {
                        delete[] photo->image_pixels[x][j];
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
        cout << "usage: ./reader2 <path-to-original-image> <path-to-transformed-image>\n\n";
        exit(EXIT_FAILURE);
    }

   
    struct image_t *II = read_ppm_file(argv[1]);
  
    int Content = (II->width * 3) + 1;

   
    const char *SHMN = "/detail_data";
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

   
    sem_t *E2 = sem_open("/sem_empty2", O_CREAT, 0666, 1);
    sem_t *F2 = sem_open("/sem_full2", O_CREAT, 0666, 0);
    sem_t *L2 = sem_open("/sem_lock2", O_CREAT, 0666, 1);

    if (E2 == SEM_FAILED || F2 == SEM_FAILED || L2 == SEM_FAILED)
    {
        perror("sem_open");
        return 1;
    }
    struct image_t *SI;

    const auto start4{std::chrono::steady_clock::now()};
    for (int x = 0; x < 1000; x++)
    {
        SI = new struct image_t;
        SI->height = II->height;
        SI->width = II->width;
        SI->image_pixels = new uint8_t **[SI->height];
        for (int a = 0; a < SI->height; a++)
        {
            SI->image_pixels[a] = new uint8_t *[SI->width];
            for (int b = 0; b < SI->width; b++)
            {
                SI->image_pixels[a][b] = new uint8_t[3];
            }
        }
        for (int a = 0; a < II->height; a++)
        {
            int sharp_buf[Content];
            int sum=0;
            sem_wait(F2);
            sem_wait(L2);

            memcpy(sharp_buf, SHM, Content * sizeof(int));

            sem_post(L2);
            sem_post(E2);
        
            for (int b = 0; b < II->width; b++)
            {
                for (int c = 0; c < 3; c++)
                {
                    SI->image_pixels[a][b][c] = II->image_pixels[a][b][c] + sharp_buf[b * 3 + c];
                    sum+=sharp_buf[b*3+c];
                }
            }
            if(sum!=sharp_buf[Content-1])
            {
                cout<<"The detail data is corrupted"<<endl;
                exit(0);
            }
        }
        if(x<999)
        free_image(SI);
    }
    const auto end4{std::chrono::steady_clock::now()};
    const std::chrono::duration<double> elapsed4{end4 - start4};
    usleep(2000);
    std::cout << "Sharpen image: " << elapsed4.count() << " seconds\n";

    const auto start5{std::chrono::steady_clock::now()};
    write_ppm_file(argv[2], SI);
    const auto end5{std::chrono::steady_clock::now()};
    const std::chrono::duration<double> elapsed_seconds5{end5 - start5};
    std::cout << "Write image: " << elapsed_seconds5.count() << " seconds\n";
   
    free_image(SI);

    sem_close(E2);
    sem_close(F2);
    sem_close(L2);

    munmap(SHM, size);

    close(SHMFD);

    return 0;
}
