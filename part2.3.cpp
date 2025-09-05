#include <iostream>
#include <chrono>
#include <fstream>
#include <cstdint>
#include <thread>
#include <atomic>
#include <vector>
#include <iostream>
#include <chrono>
#include "libppm.h"
#include <cstdint>

using namespace std;


atomic<int> current_state{0}; 
atomic<bool> data_lock{false}; 


struct image_t *II = nullptr;
struct image_t *SI = nullptr;
struct image_t *DI = nullptr;
struct image_t *SHI = nullptr;

vector<int> shared_sum;
vector<int> shared_sum2;



void free_image(struct image_t *photo) {
    if (photo != nullptr) {
        if (photo->image_pixels != nullptr) {
            for (int i = 0; i < photo->height; i++) {
                if (photo->image_pixels[i] != nullptr) {
                    for (int j = 0; j < photo->width; j++) {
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

struct image_t* allocate_image(int width, int height) {
    struct image_t *photo = new image_t;
    photo->width = width;
    photo->height = height;
    photo->image_pixels = new uint8_t**[height];
    for (int i = 0; i < height; i++) {
        photo->image_pixels[i] = new uint8_t*[width];
        for (int j = 0; j < width; j++) {
            photo->image_pixels[i][j] = new uint8_t[3];
        }
    }
    return photo;
}




void S1_smoothen(chrono::duration<double>& elapsed_time) {
    auto start = chrono::steady_clock::now();
    for (int a = 0; a < II->height; a++) {
        int sum = 0;
       
        while (current_state.load(memory_order_acquire) != 0);

        
        while (data_lock.exchange(true, memory_order_acquire));

        for (int b = 0; b < II->width; b++) {
            for (int c = 0; c < 3; c++) {
                int temp = 0;
                int m, n;
                int value = 0;
                for(int d = -1; d < 2; d++)
                {
                    for(int e = -1; e < 2; e++)
                    {
                        m = a + d;
                        n = b + e;
                        if(m < 0 || n < 0 || m >= SI->height || n >= SI->width)
                        {
                            temp = 0;
                        }
                        else
                        {
                            temp = II->image_pixels[m][n][c];
                        }
                        value += temp;
                    }
                }
                int smooth_value = value / 9;
                shared_sum[b * 3 + c] = smooth_value;
                sum = sum + smooth_value;
            }
        }
        shared_sum[II->width*3] = sum;

      
        data_lock.store(false, memory_order_release);

       
        current_state.store(1, memory_order_release);
    }
    auto end = chrono::steady_clock::now();
    elapsed_time += end - start;
}


void S2_find_details(chrono::duration<double>& elapsed_time) {
    auto start = chrono::steady_clock::now();
    for (int a = 0; a < II->height; a++) {
        int sum = 0;
        int sum2=0;
       
        while (current_state.load(memory_order_acquire) != 1);

      
        while (data_lock.exchange(true, memory_order_acquire));

        for (int b = 0; b < II->width; b++) {
            for (int c = 0; c < 3; c++) {
                int detail = II->image_pixels[a][b][c] - shared_sum[b * 3 + c];
                shared_sum2[b * 3 + c] = detail;
                sum2 +=detail;
                sum += shared_sum[b*3+c];
            }
        }
        shared_sum2[II->width*3] = sum2;
      
        data_lock.store(false, memory_order_release);   
        if(sum != shared_sum[II->width*3])
        {
            cout << "The data is corrupted in 1st connection"<<endl;
            exit(0);
        }
       
        current_state.store(2, memory_order_release);
    }
    auto end = chrono::steady_clock::now();
    elapsed_time += end - start;
}


void S3_sharpen(chrono::duration<double>& elapsed_time) {
    auto start = chrono::steady_clock::now();
    for (int x = 0; x < II->height; x++) {
        int sum = 0;
        
        while (current_state.load(memory_order_acquire) != 2);

        
        while (data_lock.exchange(true, memory_order_acquire));

        for (int b = 0; b < II->width; b++) {
            for (int c = 0; c < 3; c++) {
                
                int sharp_value = II->image_pixels[x][b][c] + shared_sum2[b * 3 + c];
                SHI->image_pixels[x][b][c] = sharp_value;
                sum+=shared_sum2[b*3+c];
            }
        }
        
        
        data_lock.store(false, memory_order_release);
        if(sum != shared_sum2[II->width*3])
        {
             cout << "The data is corrupted in 2nd connection"<<endl;
            exit(0);
        }
        
        current_state.store(0, memory_order_release);
    }
    auto end = chrono::steady_clock::now();
    elapsed_time += end - start;
}

int main(int argc, char **argv) {
    if (argc != 3) {
        cout << "usage: ./a.out <path-to-original-image> <path-to-transformed-image>\n\n";
        exit(0);
    }


    const auto start1{std::chrono::steady_clock::now()};
    II = read_ppm_file(argv[1]);
    const auto end1{std::chrono::steady_clock::now()};
    const std::chrono::duration<double> elapsed1{end1 - start1};

    
    SI = allocate_image(II->width, II->height);
    DI = allocate_image(II->width, II->height);
    SHI = allocate_image(II->width, II->height);

   
    shared_sum.resize(II->width * 3+1);
    shared_sum2.resize(II->width * 3+1);

    
    chrono::duration<double> smooth_t(0);
    chrono::duration<double> detail_t(0);
    chrono::duration<double> sharp_t(0);

 
   
    for (int i = 0; i < 1000; i++) {
       
        current_state.store(0, memory_order_release);

       
        thread T1(S1_smoothen, ref(smooth_t));
        thread T2(S2_find_details, ref(detail_t));
        thread T3(S3_sharpen, ref(sharp_t));

       
        T1.join();
        T2.join();
        T3.join();
    }


    const auto start2{std::chrono::steady_clock::now()};
    write_ppm_file(argv[2], SHI);
    const auto end2{std::chrono::steady_clock::now()};
    const std::chrono::duration<double> elapsed2{end2 - start2};

 
    free_image(II);
    free_image(SI);
    free_image(DI);
    free_image(SHI);

    // Print timing information
    std::cout << "Read image: " << elapsed1.count() << " seconds\n";
    std::cout << "Smoothen image: " << smooth_t.count() << " seconds\n";
    std::cout << "Find details: " << detail_t.count()  << " seconds\n";
    std::cout << "Sharpen image: " << sharp_t.count() << " seconds\n";
    std::cout << "Write image: " << elapsed2.count() << " seconds\n";

    return 0;
}
