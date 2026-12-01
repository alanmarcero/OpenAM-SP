/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (KONSEQUENT 73) */
/* The panel as a picture (for the README, the website and checking the look without a DAW):
 *   k37_render out.png [preset number] [scale] [shift]                                                         */
#include "../../src/PluginEditor.h"
#include <iostream>

int main(int argc, char **argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    juce::String out = argc > 1 ? argv[1] : "panel.png";
    int preset = argc > 2 ? juce::String(argv[2]).getIntValue() : 0;
    float scale = argc > 3 ? juce::String(argv[3]).getFloatValue() : 1.0f;
    bool shift = argc > 4 && juce::String(argv[4]) == "shift";
    {
        KsProcessor proc;
        proc.setCurrentProgram(preset);
        KsEditor ed(proc);
        auto &panel = ed.getPanel();
        panel.setTransform({});
        panel.shift = shift;
        auto img = panel.createComponentSnapshot(panel.getLocalBounds(), true, scale);
        juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile(out);
        f.deleteFile();
        juce::FileOutputStream os(f);
        juce::PNGImageFormat png;
        if (!png.writeImageToStream(img, os)) { std::cerr << "could not write " << out << "\n"; return 1; }
        std::cout << "wrote " << out << " (" << img.getWidth() << " x " << img.getHeight() << ")\n";
    }
    return 0;
}
