#pragma once
// Captures frames of the current framebuffer to an image sequence (written on background
// threads) and, if ffmpeg is installed, encodes them to an MP4 when recording stops.
#include <memory>
#include <string>

namespace ember {

class FrameRecorder {
public:
    FrameRecorder();
    ~FrameRecorder();
    // folder is created; frames are named frame_00001.jpg ...
    bool Start(const std::string& folder, int fps);
    void Capture(int width, int height);       // read the bound framebuffer
    std::string Stop();                         // returns the video path ("" if only images)
    bool Recording() const;
    int Frames() const;
    const std::string& Folder() const;
    static bool SaveScreenshot(const std::string& path, int width, int height);   // PNG
    static bool FfmpegAvailable();
    // The editor may also run an ffmpeg installed on the computer (PATH). Games only use an ffmpeg.exe shipped
    // next to them, so an exported game never starts other programs it didn't bring.
    static void AllowInstalledFfmpeg(bool allow);
private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

} // namespace ember
