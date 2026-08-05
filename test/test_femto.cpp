#include <iostream>
#include <k4a/k4a.h>

int main()
{
    std::cout << "Device count: "
              << k4a_device_get_installed_count()
              << std::endl;

    k4a_device_t device = nullptr;

    if (k4a_device_open(0, &device) != K4A_RESULT_SUCCEEDED)
    {
        std::cerr << "Failed to open device" << std::endl;
        return 1;
    }

    std::cout << "Device opened successfully" << std::endl;

    k4a_device_configuration_t config =
        K4A_DEVICE_CONFIG_INIT_DISABLE_ALL;

    config.depth_mode = K4A_DEPTH_MODE_NFOV_UNBINNED;
    config.color_resolution = K4A_COLOR_RESOLUTION_OFF;
    config.camera_fps = K4A_FRAMES_PER_SECOND_30;
    config.synchronized_images_only = false;

    std::cout << "Starting depth camera..." << std::endl;

    if (k4a_device_start_cameras(device, &config)
        != K4A_RESULT_SUCCEEDED)
    {
        std::cerr << "Failed to start camera" << std::endl;
        k4a_device_close(device);
        return 2;
    }

    std::cout << "Camera started successfully" << std::endl;

    k4a_capture_t capture = nullptr;

    k4a_wait_result_t result =
        k4a_device_get_capture(device, &capture, 5000);

    if (result == K4A_WAIT_RESULT_SUCCEEDED)
    {
        k4a_image_t depth = k4a_capture_get_depth_image(capture);

        if (depth)
        {
            std::cout
                << "Depth image: "
                << k4a_image_get_width_pixels(depth)
                << " x "
                << k4a_image_get_height_pixels(depth)
                << std::endl;

            k4a_image_release(depth);
        }

        k4a_capture_release(capture);
    }
    else
    {
        std::cerr << "Failed to receive depth capture: "
                  << result << std::endl;
    }

    k4a_device_stop_cameras(device);
    k4a_device_close(device);

    return 0;
}
