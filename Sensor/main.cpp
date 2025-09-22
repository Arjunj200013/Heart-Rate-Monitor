#include <memory>
#include <egt/ui>
#include <egt/uiloader.h>
#include <egt/detail/string.h>
#include <random>
#include <iostream>
#include <fstream>
#include <sstream>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <future>
#include <sys/ioctl.h>
#include <chrono>

extern "C" {
    #include <linux/i2c-dev.h>
    #include <i2c/smbus.h>
}

// --- Constants ---
constexpr int kWindowSize = 5;
constexpr int kBufSize = 300;
constexpr int kSampleCount = 200;
constexpr int kI2CAddr = 0x57;
constexpr char kI2CDevice[] = "/dev/i2c-1";
constexpr char kUiFile[] = "file:/root/ui.xml";
constexpr char kDataFile[] = "/root/data.txt";

// --- Globals ---
int file = -1;
int red_buf[kBufSize] = {0}, ir_buf[kBufSize] = {0}, spo2_graph[kBufSize] = {0};
__u32 hr = 0;
float spo2 = 0;
float temperature = 0.0;
__u8 r_ptr = 0, w_ptr = 0;
__u16 sense_count = 0;
egt::LineChart spline;
egt::LineChart hline;
int current_time = 0;

// --- Utility Functions ---

void wait_us(unsigned int us)
{
    usleep(us);
}

/**
 * Simple moving average filter.
 */
void moving_average(int *signal, int n)
{
    for (int i = 0; i < n - kWindowSize + 1; ++i)
    {
        int sum = 0;
        for (int j = i; j < kWindowSize + i; ++j)
            sum += signal[j];
        signal[i] = sum / kWindowSize;
    }
}

/**
 * Heart rate calculation from IR data.
 */
void calculate_heart_rate(int *data, int n, int /*pre*/)
{
    int min = 20000, min_index = 0;
    int low[5] = {0};
    int index = 0, num_low = 1;

    for (int i = 20; i < 100; ++i)
    {
        if (data[i] < min)
        {
            min = data[i];
            min_index = i;
        }
    }
    low[0] = min_index;
    index = low[0];

    while (index + 60 < n - 1 && num_low < 5)
    {
        min = 20000;
        min_index = 0;
        for (int i = index + 60; i < index + 100; ++i)
        {
            if (data[i] < min)
            {
                min = data[i];
                min_index = i;
            }
        }
        index = min_index;
        low[num_low++] = index;
    }

    int sum = 0;
    for (int i = 1; i < num_low; ++i)
        sum += (low[i] - low[i - 1]);

    if (num_low > 1)
        hr = 6000 / (sum / (num_low - 1));
    else
        hr = 0;
}

/**
 * Read temperature from MAX30100 sensor.
 */
float getTempFromMax30100()
{
    // Enable temperature
    if (i2c_smbus_write_byte_data(file, 0x06, 0x08) < 0)
    {
        std::cerr << "Failed to enable temperature sensor\n";
        exit(1);
    }
    if (i2c_smbus_write_byte(file, 0x16) < 0)
    {
        std::cerr << "Failed to write to the i2c bus\n";
        close(file);
        exit(1);
    }
    wait_us(12000);

    __s32 d1 = i2c_smbus_read_byte_data(file, 0x16);
    if (d1 < 0)
    {
        std::cerr << "Failed to read from the i2c bus\n";
        close(file);
        exit(1);
    }
    __s32 d2 = i2c_smbus_read_byte_data(file, 0x16);
    if (d2 < 0)
    {
        std::cerr << "Failed to read from the i2c bus\n";
        close(file);
        exit(1);
    }
    return d1 + (float)(d2 * 0.0625);
}

/**
 * Map function for value scaling.
 */
int32_t map(int16_t value, int32_t input_min, int32_t input_max, int32_t output_min, int32_t output_max)
{
    return output_min + ((value - input_min) * (output_max - output_min)) / (input_max - input_min);
}

/**
 * Calculate SpO2 from red and IR buffers.
 */
void calculate_spo2(int *red_buf, int *ir_buf, int n)
{
    float red = 0, ir = 0;
    for (int i = 0; i < n; ++i)
    {
        red += red_buf[i];
        ir += ir_buf[i];
        if (ir_buf[i] != 0)
            spo2_graph[i] = 110 - (25 * (red_buf[i] / ir_buf[i]));
        else
            spo2_graph[i] = 0;
    }
    if (ir != 0)
        spo2 = 110 - (25 * (red / ir));
    else
        spo2 = 0;
    spo2 = map(spo2, 75, 99, 94, 99);
}

/**
 * Read SpO2 and heart rate from MAX30100.
 */
void getSpo2ReadingFromMax30100()
{
    static int count = 0;

    i2c_smbus_write_byte_data(file, 0x02, 0x00);
    i2c_smbus_write_byte_data(file, 0x03, 0x00);
    i2c_smbus_write_byte_data(file, 0x04, 0x00);
    i2c_smbus_write_byte_data(file, 0x06, 0x03);
    i2c_smbus_write_byte_data(file, 0x07, 0xE7);
    i2c_smbus_write_byte_data(file, 0x09, 0x39);

    w_ptr = i2c_smbus_read_byte_data(file, 0x02);
    r_ptr = i2c_smbus_read_byte_data(file, 0x04);

    while (((16 + r_ptr - w_ptr) % 16) > 1)
    {
        w_ptr = i2c_smbus_read_byte_data(file, 0x02);
        r_ptr = i2c_smbus_read_byte_data(file, 0x04);
    }

    __u16 d1 = i2c_smbus_read_byte(file);
    __u16 d2 = i2c_smbus_read_byte(file);
    __u16 d3 = i2c_smbus_read_byte(file);
    __u16 d4 = i2c_smbus_read_byte(file);

    if (d1 < 0 || d2 < 0 || d3 < 0 || d4 < 0)
    {
        std::cerr << "Failed to read from the i2c bus\n";
        close(file);
        exit(1);
    }

    __u16 ir = (d1 << 8) | d2;
    __u16 red = (d3 << 8) | d4;
    ir_buf[sense_count] = ir;
    red_buf[sense_count] = red;

    if ((ir == 0) || (red == 0))
        count++;
    if (count > 16)
    {
        spo2 = 0;
        hr = 0;
        temperature = 0;
        count = 0;
        sense_count = 0;
        return;
    }

    sense_count++;
    if (sense_count >= kSampleCount)
    {
        moving_average(ir_buf, kSampleCount);
        moving_average(red_buf, kSampleCount);
        calculate_spo2(red_buf, ir_buf, kSampleCount);
        calculate_heart_rate(ir_buf, kSampleCount, hr);
        sense_count = 0;
        temperature = getTempFromMax30100();
    }
}

/**
 * Update EGT charts with new data.
 */
void graph_test()
{
    egt::ChartItemArray data;
    if (sense_count > 100)
    {
        for (int i = 1; i < 100; ++i)
        {
            data.add(i, red_buf[20 + i]);
            spline.add_data(data);
            while (spline.data_size() >= 100)
                spline.remove_data(i);
        }
    }
    current_time += 1;

    egt::ChartItemArray data1;
    data1.add(current_time, hr);
    hline.add_data(data1);
    if (hline.data_size() > 20)
        hline.remove_data(1);
}

/**
 * Initialize I2C device.
 */
void init_i2c()
{
    file = open(kI2CDevice, O_RDWR);
    if (file < 0)
    {
        std::cerr << "Can't open the I2C device\n";
        exit(1);
    }
    if (ioctl(file, I2C_SLAVE, kI2CAddr) < 0)
    {
        std::cerr << "Error in ioctl\n";
        close(file);
        exit(1);
    }
}

/**
 * Main application entry point.
 */
int main(int argc, char **argv)
{
    egt::Application app(argc, argv);
    egt::experimental::UiLoader loader;
    auto window = std::static_pointer_cast<egt::Window>(loader.load(kUiFile));

    auto h_sizer = window->find_child<egt::HorizontalBoxSizer>("spO2_graph");
    spline.label("", "", "");
    spline.font(egt::Font(22));
    spline.line_width(3);
    spline.grid_style(egt::LineChart::GridFlag::box_ticks);
    spline.color(egt::Palette::ColorId::bg, egt::Palette::black);
    spline.color(egt::Palette::ColorId::label_text, egt::Palette::white);
    spline.color(egt::Palette::ColorId::button_bg, egt::Palette::black);
    spline.color(egt::Palette::ColorId::button_fg, egt::Palette::lightgreen);
    h_sizer->add(expand(spline));

    auto ht_sizer = window->find_child<egt::HorizontalBoxSizer>("bpm_graph");
    hline.label("", "", "");
    hline.font(egt::Font(22));
    hline.line_width(3);
    hline.grid_style(egt::LineChart::GridFlag::box_ticks);
    hline.color(egt::Palette::ColorId::bg, egt::Palette::black);
    hline.color(egt::Palette::ColorId::label_text, egt::Palette::white);
    hline.color(egt::Palette::ColorId::button_bg, egt::Palette::black);
    hline.color(egt::Palette::ColorId::button_fg, egt::Palette::lightsalmon);
    ht_sizer->add(expand(hline));

    auto spO2_label = window->find_child<egt::Label>("Label24");
    auto hr_label = window->find_child<egt::Label>("Label35");
    auto temp_label = window->find_child<egt::Label>("Label31");

    system("touch /root/data.txt");
    init_i2c();

    egt::PeriodicTimer timer2(std::chrono::milliseconds(1000));
    egt::PeriodicTimer timer(std::chrono::milliseconds(375));
    egt::PeriodicTimer timer1(std::chrono::milliseconds(12));

    timer.on_timeout([&]() {
        egt::asio::post(graph_test);
    });

    timer2.on_timeout([&]() {
        int spo2_value = spo2;
        int ht_value = hr;
        float temp_value = temperature;
        spO2_label->text(egt::detail::format(spo2_value, 0));
        hr_label->text(egt::detail::format(ht_value, 0));
        temp_label->text(egt::detail::format(temp_value, 1));
        char message[100];
        snprintf(message, sizeof(message), "echo %d %d %.1f > %s", ht_value, spo2_value, temp_value, kDataFile);
        system(message);
    });

    timer1.on_timeout([&]() {
        getSpo2ReadingFromMax30100();
    });

    timer.start();
    timer1.start();
    timer2.start();

    window->show();
    int ret = app.run();

    if (file >= 0)
        close(file);

    return ret;
}
