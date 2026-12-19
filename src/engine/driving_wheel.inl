// Included once by window.cpp, which already owns GLFW's native Win32 interface.
#include "engine/driving_wheel.h"
#include <cstring>
#ifdef _WIN32
#ifndef DIRECTINPUT_VERSION
#define DIRECTINPUT_VERSION 0x0800
#endif
#include <dinput.h>
#pragma comment(lib,"dinput8.lib")
#pragma comment(lib,"dxguid.lib")
namespace vibe::driving_wheel {
namespace {
struct Wheel {
    IDirectInput8W* api=nullptr;
    IDirectInputDevice8W* device=nullptr;
    IDirectInputEffect* effect=nullptr;
    DWORD axes[2]{}, pedals[2]{};
    int count=0;
    LONG neutral[2]{};
    float force=0;
    bool ready=false;
    ~Wheel() { close(); }
    void close() {
        if (effect) { effect->Stop(); effect->Release(); effect=nullptr; }
        if (device) { device->Unacquire(); device->Release(); device=nullptr; }
        if (api) { api->Release(); api=nullptr; }
        ready=false; count=0; force=0;
    }
    static BOOL CALLBACK detect(const DIDEVICEINSTANCEW* info,void* context) {
        auto& self=*static_cast<Wheel*>(context);
        if (GET_DIDEVICE_TYPE(info->dwDevType)!=DI8DEVTYPE_DRIVING) return DIENUM_CONTINUE;
        return SUCCEEDED(self.api->CreateDevice(info->guidInstance,&self.device,nullptr)) ?
            DIENUM_STOP:DIENUM_CONTINUE;
    }
    bool open(HWND hwnd) {
        if (FAILED(DirectInput8Create(GetModuleHandleW(nullptr),DIRECTINPUT_VERSION,IID_IDirectInput8W,
                    reinterpret_cast<void**>(&api),nullptr))) return false;
        api->EnumDevices(DI8DEVCLASS_GAMECTRL,detect,this,DIEDFL_ATTACHEDONLY);
        if (!device || FAILED(device->SetDataFormat(&c_dfDIJoystick2)) ||
            FAILED(device->SetCooperativeLevel(hwnd,DISCL_EXCLUSIVE|DISCL_FOREGROUND))) return false;
        for (DWORD id:{DWORD(DIJOFS_X),DWORD(DIJOFS_Y),DWORD(DIJOFS_RZ),DWORD(DIJOFS_Z),
                       DWORD(DIJOFS_RY),DWORD(DIJOFS_RX),DWORD(DIJOFS_SLIDER(0)),DWORD(DIJOFS_SLIDER(1))}) {
            DIPROPRANGE range{};
            range.diph={sizeof(range),sizeof(range.diph),id,DIPH_BYOFFSET};
            range.lMin=-10000; range.lMax=10000;
            if (FAILED(device->SetProperty(DIPROP_RANGE,&range.diph))) {
                if (id==DIJOFS_X) return false;
                continue;
            }
            if (id!=DIJOFS_X && count<2) pedals[count++]=id;
        }
        DIPROPDWORD autocenter{};
        autocenter.diph={sizeof(autocenter),sizeof(autocenter.diph),0,DIPH_DEVICE};
        autocenter.dwData=DIPROPAUTOCENTER_OFF;
        device->SetProperty(DIPROP_AUTOCENTER,&autocenter.diph);
        if (FAILED(device->Acquire())) return false;
        axes[0]=DIJOFS_X;
        LONG direction=10000;
        DICONSTANTFORCE load{};
        DIEFFECT e{};
        e.dwSize=sizeof(e); e.dwFlags=DIEFF_CARTESIAN|DIEFF_OBJECTOFFSETS;
        e.dwDuration=80000; e.dwGain=DI_FFNOMINALMAX; e.dwTriggerButton=DIEB_NOTRIGGER;
        e.cAxes=1; e.rgdwAxes=axes; e.rglDirection=&direction;
        e.cbTypeSpecificParams=sizeof(load); e.lpvTypeSpecificParams=&load;
        device->CreateEffect(GUID_ConstantForce,&e,&effect,nullptr);
        log::infof("[wheel] steering enabled, %d pedals, force feedback %s",count,effect ? "on":"unavailable");
        return true;
    }
    Sample poll(float nm,float dt,bool swap,float gain) {
        DIJOYSTATE2 state{};
        if (FAILED(device->Poll()) || FAILED(device->GetDeviceState(sizeof(state),&state))) {
            if (effect) effect->Stop();
            force=0;
            if (FAILED(device->Acquire())) close();
            return {};
        }
        Sample result{true,std::clamp(state.lX*.0001f,-1.f,1.f)};
        for (int i=0;i<count;++i) {
            LONG value{};
            std::memcpy(&value,reinterpret_cast<const unsigned char*>(&state)+pedals[i],sizeof(value));
            if (!ready) neutral[i]=value;
            const float p=pedal(float(neutral[i]),float(value));
            if ((i==0)!=swap) result.gas=p; else result.brake=p;
        }
        ready=true;
        if (effect) {
            force=feedback(force,nm,dt,gain);
            DICONSTANTFORCE load{LONG(10000*force)};
            DIEFFECT e{}; e.dwSize=sizeof(e); e.cbTypeSpecificParams=sizeof(load); e.lpvTypeSpecificParams=&load;
            // Each update expires independently if simulation stops or loses focus.
            effect->SetParameters(&e,DIEP_TYPESPECIFICPARAMS|DIEP_START);
        }
        return result;
    }
} wheel;
}
void release() { wheel.close(); }
Sample read(GLFWwindow* window,float nm,float dt) {
    if (!window || !glfwGetWindowAttrib(window,GLFW_FOCUSED)) { release(); return {}; }
    static bool held=false,swap=false;
    static float gain=.55f;
    const bool ctrl=glfwGetKey(window,GLFW_KEY_LEFT_CONTROL)==GLFW_PRESS;
    const bool start=ctrl && glfwGetKey(window,GLFW_KEY_F8)==GLFW_PRESS;
    const bool switch_pedals=ctrl && glfwGetKey(window,GLFW_KEY_F11)==GLFW_PRESS;
    const bool invert=ctrl && glfwGetKey(window,GLFW_KEY_F10)==GLFW_PRESS;
    if (!held) {
        if (start) {
            if (wheel.device) release();
            else if (!wheel.open(glfwGetWin32Window(window))) {
                release(); log::infof("[wheel] no available driving wheel");
            }
        }
        if (switch_pedals) swap=!swap;
        if (invert) gain=-gain;
    }
    held=start || switch_pedals || invert;
    return wheel.device ? wheel.poll(nm,dt,swap,gain):Sample{};
}
} // namespace vibe::driving_wheel
#else
namespace vibe::driving_wheel {
Sample read(GLFWwindow*,float,float) { return {}; }
void release() {}
}
#endif
