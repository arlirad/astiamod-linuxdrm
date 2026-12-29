// Vulkan userspace probe for the linuxdrm QEMU smoke: load the Khronos loader,
// let it discover the Mesa virtio-gpu Venus ICD, create a queued device, clear
// an offscreen image and read the pixels back through a host-visible buffer.

#include <vulkan/vulkan.h>

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail(const char* what, long value) {
    printf("VULKAN_PROBE_FAIL: %s (%ld)\n", what, value);

    return 1;
}

static uint32_t find_memory_type(const VkPhysicalDeviceMemoryProperties* props,
                                 uint32_t type_bits, VkMemoryPropertyFlags required) {
    for (uint32_t i = 0; i < props->memoryTypeCount; i++) {
        if ((type_bits & (1u << i)) == 0)
            continue;

        if ((props->memoryTypes[i].propertyFlags & required) == required)
            return i;
    }

    return UINT32_MAX;
}

int main(void) {
    VkApplicationInfo app_info = {
        .sType              = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName   = "astia-vulkan-probe",
        .applicationVersion = 1,
        .pEngineName        = "astia",
        .engineVersion      = 1,
        .apiVersion         = VK_API_VERSION_1_0,
    };
    VkInstanceCreateInfo instance_info = {
        .sType            = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &app_info,
    };
    VkInstance instance = VK_NULL_HANDLE;
    VkResult   result   = vkCreateInstance(&instance_info, NULL, &instance);

    if (result != VK_SUCCESS)
        return fail("vkCreateInstance", result);

    printf("vulkan probe: instance created\n");

    uint32_t device_count = 0;

    result = vkEnumeratePhysicalDevices(instance, &device_count, NULL);

    if (result != VK_SUCCESS || device_count == 0)
        return fail("vkEnumeratePhysicalDevices(count)", result);

    VkPhysicalDevice devices[4] = {};

    if (device_count > 4)
        device_count = 4;

    result = vkEnumeratePhysicalDevices(instance, &device_count, devices);

    if (result != VK_SUCCESS || device_count == 0)
        return fail("vkEnumeratePhysicalDevices", result);

    VkPhysicalDeviceProperties props = {};

    vkGetPhysicalDeviceProperties(devices[0], &props);
    printf("vulkan probe: device=%s api=%u.%u.%u driver=%u\n", props.deviceName,
           VK_VERSION_MAJOR(props.apiVersion), VK_VERSION_MINOR(props.apiVersion),
           VK_VERSION_PATCH(props.apiVersion), props.driverVersion);
    printf("vulkan probe: device_type=%d vendor=0x%x device=0x%x\n", props.deviceType,
           props.vendorID, props.deviceID);

    uint32_t family_count = 0;

    vkGetPhysicalDeviceQueueFamilyProperties(devices[0], &family_count, NULL);

    if (family_count == 0)
        return fail("vkGetPhysicalDeviceQueueFamilyProperties", 0);

    VkQueueFamilyProperties families[16] = {};
    uint32_t                family_limit = family_count > 16 ? 16 : family_count;

    vkGetPhysicalDeviceQueueFamilyProperties(devices[0], &family_limit, families);

    uint32_t family = UINT32_MAX;

    for (uint32_t i = 0; i < family_limit; i++) {
        printf("vulkan probe: queue family %u flags=0x%x queues=%u\n", i,
               families[i].queueFlags, families[i].queueCount);

        if (families[i].queueCount > 0 && family == UINT32_MAX)
            family = i;
    }

    if (family == UINT32_MAX)
        return fail("no queue family", family_count);

    float priority = 1.0f;

    VkDeviceQueueCreateInfo queue_info = {
        .sType            = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex = family,
        .queueCount       = 1,
        .pQueuePriorities = &priority,
    };
    VkDeviceCreateInfo device_info = {
        .sType                = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .queueCreateInfoCount = 1,
        .pQueueCreateInfos    = &queue_info,
    };
    VkDevice device = VK_NULL_HANDLE;

    result = vkCreateDevice(devices[0], &device_info, NULL, &device);
    if (result != VK_SUCCESS)
        return fail("vkCreateDevice", result);

    VkQueue queue = VK_NULL_HANDLE;

    vkGetDeviceQueue(device, family, 0, &queue);

    if (queue == VK_NULL_HANDLE)
        return fail("vkGetDeviceQueue", 0);

    VkPhysicalDeviceMemoryProperties memory_props = {};

    vkGetPhysicalDeviceMemoryProperties(devices[0], &memory_props);

    const uint32_t     width       = 64;
    const uint32_t     height      = 64;
    const VkDeviceSize buffer_size = (VkDeviceSize) width * height * 4;
    VkImageCreateInfo  image_info  = {
          .sType       = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
          .imageType   = VK_IMAGE_TYPE_2D,
          .format      = VK_FORMAT_R8G8B8A8_UNORM,
          .extent      = {width, height, 1},
          .mipLevels   = 1,
          .arrayLayers = 1,
          .samples     = VK_SAMPLE_COUNT_1_BIT,
          .tiling      = VK_IMAGE_TILING_OPTIMAL,
          .usage       = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
          .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
          .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
    };
    VkImage image = VK_NULL_HANDLE;

    result = vkCreateImage(device, &image_info, NULL, &image);
    if (result != VK_SUCCESS)
        return fail("vkCreateImage", result);

    VkMemoryRequirements image_reqs = {};

    vkGetImageMemoryRequirements(device, image, &image_reqs);

    const uint32_t image_type = find_memory_type(&memory_props, image_reqs.memoryTypeBits,
                                                 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (image_type == UINT32_MAX)
        return fail("image memory type", image_reqs.memoryTypeBits);

    VkMemoryAllocateInfo image_alloc = {
        .sType           = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize  = image_reqs.size,
        .memoryTypeIndex = image_type,
    };
    VkDeviceMemory image_memory = VK_NULL_HANDLE;

    result = vkAllocateMemory(device, &image_alloc, NULL, &image_memory);
    if (result != VK_SUCCESS)
        return fail("vkAllocateMemory(image)", result);

    result = vkBindImageMemory(device, image, image_memory, 0);
    if (result != VK_SUCCESS)
        return fail("vkBindImageMemory", result);

    VkBufferCreateInfo buffer_info = {
        .sType       = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size        = buffer_size,
        .usage       = VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
    };
    VkBuffer buffer = VK_NULL_HANDLE;

    result = vkCreateBuffer(device, &buffer_info, NULL, &buffer);
    if (result != VK_SUCCESS)
        return fail("vkCreateBuffer", result);

    VkMemoryRequirements buffer_reqs = {};

    vkGetBufferMemoryRequirements(device, buffer, &buffer_reqs);

    const uint32_t buffer_type = find_memory_type(
        &memory_props, buffer_reqs.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (buffer_type == UINT32_MAX)
        return fail("buffer memory type", buffer_reqs.memoryTypeBits);

    VkMemoryAllocateInfo buffer_alloc = {
        .sType           = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize  = buffer_reqs.size,
        .memoryTypeIndex = buffer_type,
    };
    VkDeviceMemory buffer_memory = VK_NULL_HANDLE;

    result = vkAllocateMemory(device, &buffer_alloc, NULL, &buffer_memory);
    if (result != VK_SUCCESS)
        return fail("vkAllocateMemory(buffer)", result);

    result = vkBindBufferMemory(device, buffer, buffer_memory, 0);
    if (result != VK_SUCCESS)
        return fail("vkBindBufferMemory", result);

    VkCommandPoolCreateInfo pool_info = {
        .sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags            = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
        .queueFamilyIndex = family,
    };
    VkCommandPool pool = VK_NULL_HANDLE;

    result = vkCreateCommandPool(device, &pool_info, NULL, &pool);
    if (result != VK_SUCCESS)
        return fail("vkCreateCommandPool", result);

    VkCommandBufferAllocateInfo cmd_info = {
        .sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool        = pool,
        .level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1,
    };
    VkCommandBuffer command = VK_NULL_HANDLE;

    result = vkAllocateCommandBuffers(device, &cmd_info, &command);
    if (result != VK_SUCCESS)
        return fail("vkAllocateCommandBuffers", result);

    VkCommandBufferBeginInfo begin_info = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };

    result = vkBeginCommandBuffer(command, &begin_info);
    if (result != VK_SUCCESS)
        return fail("vkBeginCommandBuffer", result);

    const VkImageSubresourceRange range = {
        .aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT,
        .baseMipLevel   = 0,
        .levelCount     = 1,
        .baseArrayLayer = 0,
        .layerCount     = 1,
    };
    const VkImageMemoryBarrier to_transfer_dst = {
        .sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask       = 0,
        .dstAccessMask       = VK_ACCESS_TRANSFER_WRITE_BIT,
        .oldLayout           = VK_IMAGE_LAYOUT_UNDEFINED,
        .newLayout           = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image               = image,
        .subresourceRange    = range,
    };

    vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1,
                         &to_transfer_dst);

    const VkClearColorValue clear_color = {.float32 = {0.0f, 1.0f, 0.0f, 1.0f}};

    vkCmdClearColorImage(command, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                         &clear_color, 1, &range);

    const VkImageMemoryBarrier to_transfer_src = {
        .sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask       = VK_ACCESS_TRANSFER_WRITE_BIT,
        .dstAccessMask       = VK_ACCESS_TRANSFER_READ_BIT,
        .oldLayout           = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        .newLayout           = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image               = image,
        .subresourceRange    = range,
    };

    vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1,
                         &to_transfer_src);

    const VkBufferImageCopy copy_region = {
        .imageSubresource =
            {
                .aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT,
                .mipLevel       = 0,
                .baseArrayLayer = 0,
                .layerCount     = 1,
            },
        .imageExtent = {width, height, 1},
    };

    vkCmdCopyImageToBuffer(command, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer,
                           1, &copy_region);

    const VkImageMemoryBarrier to_host = {
        .sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask       = VK_ACCESS_TRANSFER_WRITE_BIT,
        .dstAccessMask       = VK_ACCESS_HOST_READ_BIT,
        .oldLayout           = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        .newLayout           = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image               = image,
        .subresourceRange    = range,
    };

    vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_HOST_BIT, 0, 0, NULL, 0, NULL, 1, &to_host);

    result = vkEndCommandBuffer(command);
    if (result != VK_SUCCESS)
        return fail("vkEndCommandBuffer", result);

    VkSubmitInfo submit_info = {
        .sType              = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .commandBufferCount = 1,
        .pCommandBuffers    = &command,
    };

    result = vkQueueSubmit(queue, 1, &submit_info, VK_NULL_HANDLE);
    if (result != VK_SUCCESS)
        return fail("vkQueueSubmit", result);

    result = vkQueueWaitIdle(queue);
    if (result != VK_SUCCESS)
        return fail("vkQueueWaitIdle", result);

    void* mapped = NULL;

    result = vkMapMemory(device, buffer_memory, 0, buffer_size, 0, &mapped);
    if (result != VK_SUCCESS)
        return fail("vkMapMemory", result);

    const uint8_t* pixels = mapped;

    int mismatch = -1;

    for (uint32_t i = 0; i < width * height; i++) {
        const uint8_t* pixel = pixels + (size_t) i * 4;

        if (pixel[0] != 0 || pixel[1] != 255 || pixel[2] != 0 || pixel[3] != 255) {
            mismatch = (int) i;

            break;
        }
    }

    if (mismatch >= 0) {
        const uint8_t* pixel = pixels + (size_t) mismatch * 4;

        printf("vulkan probe: pixel %d = %u,%u,%u,%u\n", mismatch, pixel[0], pixel[1],
               pixel[2], pixel[3]);

        return fail("offscreen clear readback", mismatch);
    }

    vkUnmapMemory(device, buffer_memory);
    printf("vulkan probe: offscreen clear ok\n");

    vkDestroyCommandPool(device, pool, NULL);
    vkDestroyBuffer(device, buffer, NULL);
    vkFreeMemory(device, buffer_memory, NULL);
    vkDestroyImage(device, image, NULL);
    vkFreeMemory(device, image_memory, NULL);
    vkDestroyDevice(device, NULL);
    vkDestroyInstance(instance, NULL);

    printf("VULKAN_PROBE_OK\n");

    return 0;
}
