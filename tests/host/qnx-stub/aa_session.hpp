// Syntax-check stand-in for NBT-AAD's milestone-7 src/aa_session.hpp (tests/host/check_capture.sh only; never shipped).
// Only the names aa_video_capture.cpp uses, with the same signatures; nothing here does anything.
#ifndef REQ091_STUB_AA_SESSION_HPP
#define REQ091_STUB_AA_SESSION_HPP
#include <stddef.h>
#include <stdint.h>
#include <string>
#include <vector>
namespace nbt {
// REQ-091 A3: the phone status types of patches/0004-nbt-aad-telephony-phone-status.patch
struct PhoneStatusCall {
    uint32_t state;
    uint32_t duration_seconds;
    std::string number;
    std::string caller;
};
struct PhoneStatusInfo {
    std::vector<PhoneStatusCall> calls;
    uint32_t signal_strength;
    bool has_signal;
};
class AASession {
public:
    bool start(int) { return true; }
    void stop() {}
    bool isActive() const { return true; }
    void postVideoFocus(bool) {}
    void postVideoConsumed(unsigned, bool) {}
    void postByeBye() {}
    void postMicData(const unsigned char*, size_t) {}
    template <class A, class B> void postKeyEvent(A, B) {}
    template <class A, class B> void postRelativeEvent(A, B) {}
    template <class A, class B> void setVideoFrameCallback(A, B) {}
    template <class A, class B> void setCodecConfigCallback(A, B) {}
    template <class A, class B> void setVideoFocusCallback(A, B) {}
    template <class A, class B> void setNavStatusCallback(A, B) {}
    template <class A, class B> void setMediaStatusCallback(A, B) {}
    template <class A, class B> void setAudioStateCallback(A, B) {}
    template <class A, class B> void setAudioFrameCallback(A, B) {}
    template <class A, class B> void setMicRequestCallback(A, B) {}
    template <class A, class B> void setPhoneStatusCallback(A, B) {}
    void setVideoAckGate(bool) {}
};
} // namespace nbt
#endif
