#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <conio.h>
#include <hidsdi.h>
#include <setupapi.h>

#pragma comment(lib, "hid.lib")
#pragma comment(lib, "setupapi.lib")

#define TARGET_VENDOR_ID    0x0000
#define TARGET_PRODUCT_ID   0x0000

#define REPORT_ID_MOUSE_OUTPUT      0x02
#define REPORT_ID_KEYBOARD_OUTPUT   0x04
#define REPORT_ID_CONSUMER_OUTPUT   0x06

#pragma pack(1)
typedef struct {
    BYTE reportId;
    BYTE buttons;
    CHAR x;
    CHAR y;
} MOUSE_REPORT;

typedef struct {
    BYTE reportId;
    BYTE modifiers;
    BYTE reserved;
    BYTE keyCodes[6];
} KEYBOARD_REPORT;

typedef struct {
    BYTE reportId;
    BYTE buttons;
} CONSUMER_REPORT;
#pragma pack()

static HANDLE OpenHidDevice(void)
{
    GUID                            hidGuid;
    HDEVINFO                        devInfo;
    SP_DEVICE_INTERFACE_DATA        ifData;
    PSP_DEVICE_INTERFACE_DETAIL_DATA detailData;
    DWORD                           requiredSize;
    DWORD                           i;
    HANDLE                          device;
    HIDD_ATTRIBUTES                 attrs;

    HidD_GetHidGuid(&hidGuid);

    devInfo = SetupDiGetClassDevs(&hidGuid, NULL, NULL,
                                  DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devInfo == INVALID_HANDLE_VALUE) {
        printf("[ERROR] SetupDiGetClassDevs failed (%lu)\n", GetLastError());
        return INVALID_HANDLE_VALUE;
    }

    ifData.cbSize = sizeof(SP_DEVICE_INTERFACE_DATA);

    for (i = 0; SetupDiEnumDeviceInterfaces(devInfo, NULL, &hidGuid,
                                             i, &ifData); i++) {
        requiredSize = 0;
        SetupDiGetDeviceInterfaceDetailA(devInfo, &ifData, NULL, 0,
                                         &requiredSize, NULL);

        detailData = (PSP_DEVICE_INTERFACE_DETAIL_DATA)malloc(requiredSize);
        if (!detailData)
            continue;

        detailData->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA);

        if (!SetupDiGetDeviceInterfaceDetailA(devInfo, &ifData, detailData,
                                              requiredSize, NULL, NULL)) {
            free(detailData);
            continue;
        }

        device = CreateFileA(detailData->DevicePath,
                             GENERIC_READ | GENERIC_WRITE,
                             FILE_SHARE_READ | FILE_SHARE_WRITE,
                             NULL, OPEN_EXISTING, 0, NULL);

        if (device != INVALID_HANDLE_VALUE) {
            attrs.Size = sizeof(HIDD_ATTRIBUTES);

            if (HidD_GetAttributes(device, &attrs) &&
                attrs.VendorID  == TARGET_VENDOR_ID &&
                attrs.ProductID == TARGET_PRODUCT_ID) {
                printf("[OK] Device found: VID=0x%04X  PID=0x%04X  Path=%s\n",
                       attrs.VendorID, attrs.ProductID,
                       detailData->DevicePath);
                free(detailData);
                SetupDiDestroyDeviceInfoList(devInfo);
                return device;
            }
            CloseHandle(device);
        }

        free(detailData);
    }

    SetupDiDestroyDeviceInfoList(devInfo);
    printf("[ERROR] Device not found (VID=0x%04X PID=0x%04X).\n"
           "        Make sure the driver is installed and loaded.\n",
           TARGET_VENDOR_ID, TARGET_PRODUCT_ID);
    return INVALID_HANDLE_VALUE;
}

/* ------------------------------------------------------------------ */
/*  Mouse helpers                                                      */
/* ------------------------------------------------------------------ */

static BOOL SendMouseReport(HANDLE dev, BYTE buttons, CHAR dx, CHAR dy)
{
    MOUSE_REPORT rpt = {0};
    rpt.reportId = REPORT_ID_MOUSE_OUTPUT;
    rpt.buttons  = buttons;
    rpt.x        = dx;
    rpt.y        = dy;
    return HidD_SetOutputReport(dev, &rpt, sizeof(rpt));
}

static void TestMouseMove(HANDLE dev)
{
    int dx, dy;
    printf("\n--- Mouse Move ---\n");
    printf("Enter X offset (-127..127): ");
    scanf_s("%d", &dx);
    printf("Enter Y offset (-127..127): ");
    scanf_s("%d", &dy);

    if (SendMouseReport(dev, 0, (CHAR)dx, (CHAR)dy))
        printf("[OK] Mouse moved (%d, %d)\n", dx, dy);
    else
        printf("[FAIL] SendMouseReport error %lu\n", GetLastError());
}

static void TestMouseClick(HANDLE dev)
{
    int btn;
    printf("\n--- Mouse Click ---\n");
    printf("Button  (1=Left  2=Right  4=Middle): ");
    scanf_s("%d", &btn);

    printf("Pressing...\n");
    if (!SendMouseReport(dev, (BYTE)btn, 0, 0)) {
        printf("[FAIL] Press error %lu\n", GetLastError());
        return;
    }
    Sleep(80);

    printf("Releasing...\n");
    if (SendMouseReport(dev, 0, 0, 0))
        printf("[OK] Click complete\n");
    else
        printf("[FAIL] Release error %lu\n", GetLastError());
}

/* ------------------------------------------------------------------ */
/*  Keyboard helpers                                                   */
/* ------------------------------------------------------------------ */

static BOOL SendKeyboardReport(HANDLE dev, BYTE modifiers, BYTE keyCode)
{
    KEYBOARD_REPORT rpt = {0};
    rpt.reportId  = REPORT_ID_KEYBOARD_OUTPUT;
    rpt.modifiers = modifiers;
    rpt.reserved  = 0;
    rpt.keyCodes[0] = keyCode;
    return HidD_SetOutputReport(dev, &rpt, sizeof(rpt));
}

static void TestKeyboardPress(HANDLE dev)
{
    int keyCode, mod;
    printf("\n--- Keyboard Key Press ---\n");
    printf("HID key code (hex, e.g. 04=A, 05=B, ..., 28=Enter): 0x");
    scanf_s("%x", &keyCode);
    printf("Modifiers    (hex, e.g. 00=none, 01=LCtrl, 02=LShift, 08=LWin): 0x");
    scanf_s("%x", &mod);

    printf("Pressing...\n");
    if (!SendKeyboardReport(dev, (BYTE)mod, (BYTE)keyCode)) {
        printf("[FAIL] Press error %lu\n", GetLastError());
        return;
    }
    Sleep(80);

    printf("Releasing...\n");
    if (SendKeyboardReport(dev, 0, 0))
        printf("[OK] Key press complete\n");
    else
        printf("[FAIL] Release error %lu\n", GetLastError());
}

/* ------------------------------------------------------------------ */
/*  Consumer / Focus Mode helpers                                      */
/* ------------------------------------------------------------------ */

static BOOL SendConsumerReport(HANDLE dev, BYTE buttons)
{
    CONSUMER_REPORT rpt = {0};
    rpt.reportId = REPORT_ID_CONSUMER_OUTPUT;
    rpt.buttons  = buttons;
    return HidD_SetOutputReport(dev, &rpt, sizeof(rpt));
}

static void TestFocusMode(HANDLE dev)
{
    printf("\n--- Toggle Focus Mode (Do Not Disturb) ---\n");

    printf("Activating...\n");
    if (!SendConsumerReport(dev, 0x01)) {
        printf("[FAIL] Activate error %lu\n", GetLastError());
        return;
    }
    Sleep(80);

    printf("Deactivating...\n");
    if (SendConsumerReport(dev, 0x00))
        printf("[OK] Focus Mode toggled\n");
    else
        printf("[FAIL] Deactivate error %lu\n", GetLastError());
}

/* ------------------------------------------------------------------ */
/*  Main                                                               */
/* ------------------------------------------------------------------ */

int main(void)
{
    HANDLE dev;
    int choice;

    printf("========================================\n");
    printf("  loki-hidriver  Test Application\n");
    printf("========================================\n\n");

    dev = OpenHidDevice();
    if (dev == INVALID_HANDLE_VALUE)
        return 1;

    for (;;) {
        printf("\n----- Menu -----\n");
        printf("  1. Mouse  - Move\n");
        printf("  2. Mouse  - Click\n");
        printf("  3. Keyboard - Press key\n");
        printf("  4. Focus Mode (Do Not Disturb) toggle\n");
        printf("  0. Exit\n");
        printf("Choice: ");
        scanf_s("%d", &choice);

        switch (choice) {
        case 1:  TestMouseMove(dev);      break;
        case 2:  TestMouseClick(dev);     break;
        case 3:  TestKeyboardPress(dev);  break;
        case 4:  TestFocusMode(dev);      break;
        case 0:
            printf("Bye.\n");
            CloseHandle(dev);
            return 0;
        default:
            printf("Invalid choice.\n");
            break;
        }
    }
}
