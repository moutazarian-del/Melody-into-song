#include <JuceHeader.h>
#include "Engine.h"
#include <BinaryData.h>
#define TSF_IMPLEMENTATION
#include "tsf.h"
using namespace juce;

class Processor : public AudioProcessor {
public:
  Processor() : AudioProcessor(BusesProperties().withOutput("Out", AudioChannelSet::stereo(), true)) {
    auto dir = File::getSpecialLocation(File::currentExecutableFile).getParentDirectory();
    for (auto f : {dir.getChildFile("GeneralUser.sf2"), dir.getSiblingFile("Resources").getChildFile("GeneralUser.sf2")}) if (loadSoundFont(f)) break; }
  ~Processor() override { if (synth) tsf_close(synth); }
  tsf* synth = nullptr; SpinLock synthLock; Reverb reverb; std::atomic<int> liveProgram{0}; int currentLive = -1;
  bool loadSoundFont(const File& file) {
    MemoryBlock data; if (!file.existsAsFile() || !file.loadFileAsData(data)) return false;
    tsf* next = tsf_load_memory(data.getData(), (int)data.getSize()); if (!next) return false;
    tsf_set_output(next, TSF_STEREO_UNWEAVED, (int)rate, -5.f); tsf_set_max_voices(next, 256);
    for (int c = 0; c <= 16; ++c) tsf_channel_set_presetnumber(next, c, 0, c == 9);
    { const SpinLock::ScopedLockType l(synthLock); std::swap(synth, next); currentLive = -1; }
    if (next) tsf_close(next); return true; }
  Settings set; std::vector<Note> melody; std::vector<Track> tracks; CriticalSection lock;
  MidiKeyboardState keys; std::atomic<bool> playing{false}, recording{false}; std::atomic<float> volume{.9f}; std::atomic<double> seekTo{-1};
  bool wasPlaying = false; AudioBuffer<float> mix; double pos = 0, rate = 44100, recPos = 0; std::map<int,std::pair<double,int>> held;

  void prepareToPlay(double sr, int block) override { rate = sr; mix.setSize(2, jmax(block, 8192)); reverb.setSampleRate(sr);
    reverb.setParameters({.55f, .45f, .18f, .85f, 1.f, 0.f}); const SpinLock::ScopedLockType l(synthLock); if (synth) tsf_set_output(synth, TSF_STEREO_UNWEAVED, (int)sr, -5.f); }
  void releaseResources() override {}
  void processBlock(AudioBuffer<float>& audio, MidiBuffer& midi) override {
    audio.clear(); keys.processNextMidiBuffer(midi, 0, audio.getNumSamples(), true);
    MidiBuffer out; const ScopedTryLock sl(lock);
    const SpinLock::ScopedTryLockType sf(synthLock); tsf* f = sf.isLocked() ? synth : nullptr;
    auto silence = [&]{ for (int c = 1; c <= 16; ++c) out.addEvent(MidiMessage::allNotesOff(c), 0); if (f) for (int c = 0; c < 16; ++c) tsf_channel_note_off_all(f, c); };
    const double step = set.bpm/60.0/rate*audio.getNumSamples();
    double jump = seekTo.exchange(-1); if (jump >= 0) { pos = jump; silence(); }
    if (f && currentLive != liveProgram) { currentLive = liveProgram; tsf_channel_set_presetnumber(f, 16, currentLive, 0); }
    // live notes sustain for as long as the key is held
    for (const auto meta : midi) { auto m = meta.getMessage(); int n = m.getNoteNumber();
      if (m.isNoteOn()) { if (f) tsf_channel_note_on(f, 16, n, m.getFloatVelocity()); if (recording) held[n] = {recPos, m.getVelocity()}; }
      else if (m.isNoteOff()) { if (f) tsf_channel_note_off(f, 16, n);
        auto it = held.find(n); if (it != held.end() && sl.isLocked()) { melody.push_back({it->second.first, std::max(.1, recPos-it->second.first), n, it->second.second}); held.erase(it); } }
      else if (m.isController() && f) tsf_channel_midi_control(f, 16, m.getControllerNumber(), m.getControllerValue()); }
    if (recording) recPos += step;
    if (playing && sl.isLocked()) { int ch = 0; bool any = false;
      for (auto& t : tracks) { ch = ch % 16 + 1; if (ch == 10) ++ch; int c = t.drums ? 10 : ch;
        bool begun = false;
        // note-offs first so repeated notes retrigger cleanly
        for (auto& n : t.notes) if (n.start+n.len >= pos && n.start+n.len < pos+step) { out.addEvent(MidiMessage::noteOff(c, n.pitch), 0); if (f) tsf_channel_note_off(f, c-1, n.pitch); }
        for (auto& n : t.notes) { if (n.start + n.len >= pos) any = true; if (!t.on || n.start < pos || n.start >= pos+step) continue;
          if (!begun) { begun = true; if (f) { tsf_channel_set_presetnumber(f, c-1, t.drums ? 0 : t.program, t.drums); tsf_channel_set_pan(f, c-1, t.drums ? .5f : .25f + .5f*((c*5)%8)/7.f); } }
          if (!t.drums) { out.addEvent(MidiMessage::pitchWheel(c, n.quarter ? 6144 : 8192), 0); if (f) tsf_channel_set_pitchwheel(f, c-1, n.quarter ? 6144 : 8192); }
          out.addEvent(MidiMessage::noteOn(c, n.pitch, (uint8)n.vel), 0); if (f) tsf_channel_note_on(f, c-1, n.pitch, n.vel/127.f); } }
      pos += step; if (!any) playing = false; }
    if (!playing && wasPlaying) silence();
    wasPlaying = playing;
    if (f) { int total = audio.getNumSamples(), size = mix.getNumSamples();
      for (int at = 0; at < total; at += size) { int len = jmin(size, total-at);
        tsf_render_float(f, mix.getWritePointer(0), len, 0); // unweaved: left block then right block
        for (int c = 0; c < audio.getNumChannels(); ++c) audio.copyFrom(c, at, mix.getReadPointer(0) + jmin(c,1)*len, len); }
      if (audio.getNumChannels() > 1) reverb.processStereo(audio.getWritePointer(0), audio.getWritePointer(1), total); }
    audio.applyGain(volume); midi.swapWith(out); }

  void generate() { const ScopedLock sl(lock); std::sort(melody.begin(), melody.end(), [](auto& a, auto& b){ return a.start < b.start; }); tracks = arrange(melody, set); pos = 0; }
  MidiFile toMidi(bool arrangement) {
    MidiFile f; f.setTicksPerQuarterNote(960); MidiMessageSequence tempo;
    tempo.addEvent(MidiMessage::tempoMetaEvent((int)(6e7/set.bpm))); tempo.addEvent(MidiMessage::timeSignatureMetaEvent(set.beats,4)); f.addTrack(tempo);
    std::vector<Track> only {{"Melody",0,false,melody}}; int ch = 0;
    for (auto& t : arrangement ? tracks : only) { MidiMessageSequence q; ch = ch % 16 + 1; if (ch == 10) ++ch; int c = t.drums ? 10 : ch;
      q.addEvent(MidiMessage::textMetaEvent(3, t.name)); if (!t.drums) q.addEvent(MidiMessage::programChange(c, t.program));
      for (auto& n : t.notes) { double a = n.start*960;
        if (!t.drums) q.addEvent(MidiMessage::pitchWheel(c, n.quarter ? 6144 : 8192), a);
        q.addEvent(MidiMessage::noteOn(c,n.pitch,(uint8)n.vel), a); q.addEvent(MidiMessage::noteOff(c,n.pitch), a+n.len*960-1); }
      f.addTrack(q); }
    return f; }
  String load(const File& file) {
    std::vector<Note> result;
    if (file.hasFileExtension("mid;midi")) { FileInputStream in(file); MidiFile f;
      if (!in.openedOk() || !f.readFrom(in) || f.getTimeFormat() <= 0) return "Could not read this MIDI file.";
      for (int i = 0; i < f.getNumTracks(); ++i) { MidiMessageSequence q(*f.getTrack(i)); q.updateMatchedPairs();
        for (auto* e : q) { auto& m = e->message;
          if (m.isTempoMetaEvent()) set.bpm = 60.0/m.getTempoSecondsPerQuarterNote();
          if (m.isNoteOn() && m.getChannel() != 10 && e->noteOffObject) result.push_back({m.getTimeStamp()/f.getTimeFormat(), (e->noteOffObject->message.getTimeStamp()-m.getTimeStamp())/f.getTimeFormat(), m.getNoteNumber(), m.getVelocity()}); } } }
    else { AudioFormatManager fm; fm.registerBasicFormats(); std::unique_ptr<AudioFormatReader> r(fm.createReaderFor(file));
      if (!r) return "Unsupported audio file.";
      int len = (int)std::min<int64>(r->lengthInSamples, (int64)(r->sampleRate*180));
      AudioBuffer<float> b((int)r->numChannels, len); r->read(&b,0,len,0,true,true); result = audioToNotes(b, r->sampleRate, set.bpm); }
    // keep the top line only
    std::sort(result.begin(), result.end(), [](auto& a, auto& b){ return a.start < b.start || (a.start == b.start && a.pitch > b.pitch); });
    std::vector<Note> top; for (auto& n : result) { if (!top.empty() && n.start - top.back().start < .08) continue;
      if (!top.empty()) top.back().len = std::min(top.back().len, n.start-top.back().start); top.push_back(n); }
    if (top.empty()) return "No notes found.";
    double off = std::floor(top[0].start); for (auto& n : top) n.start -= off;
    const ScopedLock sl(lock); melody = top; tracks.clear(); return String((int)top.size()) + " notes loaded. Press Arrange."; }

  AudioProcessorEditor* createEditor() override; bool hasEditor() const override { return true; }
  const String getName() const override { return "Score Conductor"; }
  bool acceptsMidi() const override { return true; } bool producesMidi() const override { return true; }
  double getTailLengthSeconds() const override { return 1; }
  int getNumPrograms() override { return 1; } int getCurrentProgram() override { return 0; }
  void setCurrentProgram(int) override {} const String getProgramName(int) override { return {}; } void changeProgramName(int, const String&) override {}
  void getStateInformation(MemoryBlock& d) override { MemoryOutputStream o(d,false);
    for (int v : {set.style,set.scale,set.tonic,set.beats,set.density,set.length}) o.writeInt(v);
    o.writeDouble(set.bpm); toMidi(false).writeTo(o); }
  void setStateInformation(const void* data, int size) override { MemoryInputStream in(data,(size_t)size,false);
    set.style = in.readInt(); set.scale = in.readInt(); set.tonic = in.readInt(); set.beats = in.readInt(); set.density = in.readInt(); set.length = in.readInt(); double bpm = in.readDouble();
    TemporaryFile tmp(".mid"); { FileOutputStream o(tmp.getFile()); o.writeFromInputStream(in,-1); } load(tmp.getFile()); set.bpm = bpm; generate(); }
};

class Editor : public AudioProcessorEditor, public FileDragAndDropTarget, public DragAndDropContainer, Timer {
public:
  Processor& p; MidiKeyboardComponent kb; ComboBox style, scale, tonic, meter, density, length; Slider bpm, bars, vol;
  ShapeButton play{"Play",Colour(0xff35c46a),Colour(0xff6fe39a),Colour(0xff1f9b4d)}, stop{"Stop",Colour(0xfff0b230),Colour(0xffffd06a),Colour(0xffc28a10)},
    rec{"Record",Colour(0xffe5484d),Colour(0xffff7a7e),Colour(0xffb42a30)}, back{"Rewind",Colour(0xff4aa8ff),Colour(0xff87c6ff),Colour(0xff2a7fd0)};
  Slider zoomX, zoomY; ScrollBar hbar{false}, vbar{true}; TextButton font{"Load SoundFont"}; std::unique_ptr<FileChooser> sfChooser;
  Typeface::Ptr cinzel = Typeface::createSystemTypefaceFor(BinaryData::Cinzel_ttf, BinaryData::Cinzel_ttfSize);
  std::vector<std::pair<Component*,String>> captions; std::vector<std::unique_ptr<Label>> captionLabels;
  TextButton open{"Import MIDI / Audio"}, go{"ARRANGE"}, save{"Export MIDI"}, drag{"Drag to DAW"}, clear{"Clear"};
  ToggleButton human{"Humanize"}, intro{"Intro"}; Label status; std::unique_ptr<FileChooser> chooser;
  Editor(Processor& pr) : AudioProcessorEditor(pr), p(pr), kb(pr.keys, MidiKeyboardComponent::horizontalKeyboard) {
    for (auto& s : styles) style.addItem(s.name, style.getNumItems()+1);
    for (auto& s : scales) scale.addItem(s.first, scale.getNumItems()+1);
    tonic.addItem("Auto key",1); int i = 2; for (auto* n : {"C","C#","D","Eb","E","F","F#","G","Ab","A","Bb","B"}) tonic.addItem(n,i++);
    meter.addItemList({"2/4","3/4","4/4"},1); density.addItemList({"Simple","Rich","Full"},1);
    style.setSelectedItemIndex(p.set.style); scale.setSelectedItemIndex(p.set.scale); tonic.setSelectedItemIndex(p.set.tonic+1);
    meter.setSelectedItemIndex(p.set.beats-2); density.setSelectedItemIndex(p.set.density);
    length.addItemList({"Melody only","About 2 minutes","About 3 minutes","About 4 minutes","Custom bars"},1);
    length.setSelectedItemIndex(4); bars.setRange(8,300,1); bars.setValue(p.set.length > 0 ? p.set.length : 96);
    bars.setSliderStyle(Slider::LinearHorizontal); bars.setTextBoxStyle(Slider::TextBoxRight,false,44,22);
    if (p.set.length == 0) length.setSelectedItemIndex(0);
    length.onChange = [this]{ bars.setEnabled(length.getSelectedItemIndex() == 4); };
    vol.setSliderStyle(Slider::LinearHorizontal); vol.setTextBoxStyle(Slider::NoTextBox,false,0,0); vol.setRange(0,1.5); vol.setValue(p.volume); vol.onValueChange = [this]{ p.volume = (float)vol.getValue(); };
    Path tri, sq, dot, rw; tri.addTriangle(0,0,0,20,18,10); sq.addRectangle(0,0,18,18); dot.addEllipse(0,0,20,20);
    rw.addRectangle(0,0,4,20); rw.addTriangle(20,0,20,20,5,10);
    play.setShape(tri,false,true,false); stop.setShape(sq,false,true,false); rec.setShape(dot,false,true,false); back.setShape(rw,false,true,false);
    captions = {{&style,"Musical Style"},{&scale,"Maqam / Scale"},{&tonic,"Key"},{&meter,"Time Signature"},{&density,"Arrangement Density"},{&bpm,"Tempo"},
      {&length,"Song Length"},{&bars,"Number of Bars"},{&vol,"Volume"},{&zoomX,"Zoom Time"},{&zoomY,"Zoom Tracks"}};
    for (auto* z : {&zoomX,&zoomY}) { z->setSliderStyle(Slider::LinearHorizontal); z->setTextBoxStyle(Slider::NoTextBox,false,0,0); z->onValueChange = [this]{ updateView(); }; addAndMakeVisible(z); }
    zoomX.setRange(1,32); zoomY.setRange(1,6); zoomX.setSkewFactorFromMidPoint(6);
    for (auto* b : {&hbar,&vbar}) { addAndMakeVisible(b); b->setAutoHide(false); }
    addAndMakeVisible(font); font.onClick = [this]{ sfChooser = std::make_unique<FileChooser>("Load SoundFont", File(), "*.sf2");
      sfChooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this](const FileChooser& f){ if (f.getResult() != File()) status.setText(p.loadSoundFont(f.getResult()) ? "SoundFont loaded." : "Could not load this SoundFont.", dontSendNotification); }); };
    if (!p.synth) status.setText("No sound library found: press Load SoundFont and choose an .sf2 file.", dontSendNotification);
    for (auto& c : captions) { auto l = std::make_unique<Label>(String(), c.second); l->setFont(Font(13.0f, Font::bold)); l->setColour(Label::textColourId, Colour(0xffe8b552)); addAndMakeVisible(*l); captionLabels.push_back(std::move(l)); }
    bpm.setRange(40,220,1); bpm.setValue(p.set.bpm); bpm.setSliderStyle(Slider::IncDecButtons); bpm.setTextValueSuffix(" BPM");
    human.setToggleState(p.set.humanize, dontSendNotification); intro.setToggleState(p.set.intro, dontSendNotification);
    for (Component* c : std::initializer_list<Component*>{&style,&scale,&tonic,&meter,&density,&bpm,&length,&bars,&vol,&zoomX,&zoomY,&open,&rec,&go,&play,&stop,&back,&save,&drag,&clear,&human,&intro,&status,&kb}) addAndMakeVisible(c);
    style.onChange = [this]{ p.liveProgram = styles[(size_t)style.getSelectedItemIndex()].parts[0].program; if (style.getText() == "Waltz") meter.setSelectedItemIndex(1); };
    p.liveProgram = styles[(size_t)p.set.style].parts[0].program;
    go.setColour(TextButton::buttonColourId, Colour(0xffc28a2c));
    status.setText("Drop a MIDI, WAV or MP3 file here, or press Record and play.", dontSendNotification);
    go.onClick = [this]{ read(); p.playing = false; p.generate(); status.setText(p.tracks.empty() ? "Add a melody first." : String((int)p.tracks.size())+" tracks created.", dontSendNotification); };
    play.onClick = [this]{ read(); if (p.tracks.empty()) status.setText("Press ARRANGE first.", dontSendNotification); else { if (p.pos >= songEnd()-.5) p.seekTo = 0; p.playing = true; } };
    stop.onClick = [this]{ p.playing = false; if (p.recording) { const ScopedLock sl(p.lock); p.recording = false; } };
    back.onClick = [this]{ p.seekTo = 0; };
    rec.onClick = [this]{ read(); const ScopedLock sl(p.lock); if (!p.recording) { p.melody.clear(); p.tracks.clear(); p.held.clear(); p.recPos = 0; } p.recording = !p.recording; };
    clear.onClick = [this]{ p.playing = false; const ScopedLock sl(p.lock); p.melody.clear(); p.tracks.clear(); };
    open.onClick = [this]{ chooser = std::make_unique<FileChooser>("Import", File(), "*.mid;*.midi;*.wav;*.mp3;*.aif");
      chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this](const FileChooser& f){ if (f.getResult().existsAsFile()) import(f.getResult()); }); };
    save.onClick = [this]{ chooser = std::make_unique<FileChooser>("Export", File::getSpecialLocation(File::userDocumentsDirectory).getChildFile("arrangement.mid"), "*.mid");
      chooser->launchAsync(FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this](const FileChooser& f){ if (f.getResult() != File()) write(f.getResult()); }); };
    drag.addMouseListener(this,false);
    setResizable(true,true); setResizeLimits(960,640,2200,1400); setSize(1100,760); updateView(); startTimerHz(20); }
  ~Editor() override { drag.removeMouseListener(this); }
  void mouseDrag(const MouseEvent& e) override { if (e.originalComponent == &drag && !p.tracks.empty() && !isDragAndDropActive()) {
    auto f = File::getSpecialLocation(File::tempDirectory).getChildFile("ScoreConductor.mid"); write(f); performExternalDragDropOfFiles({f.getFullPathName()}, false); } }
  void write(const File& f) { f.deleteFile(); FileOutputStream o(f); if (o.openedOk()) p.toMidi(true).writeTo(o); }
  void read() { p.set = {style.getSelectedItemIndex(), scale.getSelectedItemIndex(), tonic.getSelectedItemIndex()-1, meter.getSelectedItemIndex()+2, density.getSelectedItemIndex(), bpm.getValue(), human.getToggleState(), intro.getToggleState(), 0};
    int l = length.getSelectedItemIndex(); // minutes -> bars at the chosen tempo
    p.set.length = l <= 0 ? 0 : l == 4 ? (int)bars.getValue() : jlimit(8,300,roundToInt((l+1)*p.set.bpm/p.set.beats)); }
  void import(const File& f) { read(); p.playing = false; status.setText(p.load(f), dontSendNotification); bpm.setValue(p.set.bpm); }
  bool isInterestedInFileDrag(const StringArray&) override { return true; }
  void filesDropped(const StringArray& f, int, int) override { import(File(f[0])); }
  void timerCallback() override { rec.setAlpha(p.recording && (Time::getMillisecondCounter()/400)%2 ? .35f : 1.f); if (p.playing && zoomX.getValue() > 1) { double len = songEnd()/zoomX.getValue(); if (p.pos < hbar.getCurrentRangeStart() || p.pos > hbar.getCurrentRangeStart()+len*.95) hbar.setCurrentRangeStart(p.pos); }
    updateView(); repaint(lanes()); }
  Rectangle<int> lanes() const { return {10,230,getWidth()-36,getHeight()-248-kbHeight()}; }
  int kbHeight() const { return jlimit(70, 170, getHeight()/8); }
  double songEnd() const { double end = 16; for (auto& n : p.melody) end = std::max(end, n.start+n.len);
    for (auto& t : p.tracks) for (auto& n : t.notes) end = std::max(end, n.start+n.len); return end; }
  Rectangle<int> view() const { return lanes().withTrimmedTop(18); }
  int rowHeight() const { return (int)(view().getHeight()/(double)((int)p.tracks.size()+1)*zoomY.getValue()); }
  void updateView() { double end = songEnd(); hbar.setRangeLimits(0, end); hbar.setCurrentRange(hbar.getCurrentRangeStart(), end/zoomX.getValue());
    int total = rowHeight()*((int)p.tracks.size()+1); vbar.setRangeLimits(0, jmax(total, view().getHeight())); vbar.setCurrentRange(vbar.getCurrentRangeStart(), view().getHeight()); }
  void mouseWheelMove(const MouseEvent& e, const MouseWheelDetails& w) override {
    if (e.mods.isCommandDown()) zoomX.setValue(zoomX.getValue()*(w.deltaY > 0 ? 1.2 : 1/1.2));
    else if (e.mods.isAltDown()) zoomY.setValue(zoomY.getValue()*(w.deltaY > 0 ? 1.15 : 1/1.15));
    else if (e.mods.isShiftDown() || w.deltaX != 0) hbar.setCurrentRangeStart(hbar.getCurrentRangeStart() - (w.deltaX != 0 ? w.deltaX : w.deltaY)*hbar.getCurrentRangeSize()*.4);
    else vbar.setCurrentRangeStart(vbar.getCurrentRangeStart() - w.deltaY*120); }
  void mouseDown(const MouseEvent& e) override { if (e.originalComponent != this || !lanes().contains(e.getPosition()) || p.tracks.empty()) return;
    if (e.x < lanes().getX()+140) { int row = (int)((e.y-view().getY()+vbar.getCurrentRangeStart())/jmax(1,rowHeight()))-1;
      if (e.y >= view().getY() && row >= 0 && row < (int)p.tracks.size()) p.tracks[(size_t)row].on = !p.tracks[(size_t)row].on; }
    else p.seekTo = jlimit(0.0, songEnd(), hbar.getCurrentRangeStart() + (e.x-lanes().getX()-140.0)/(lanes().getWidth()-140)*hbar.getCurrentRangeSize()); }
  void paint(Graphics& g) override {
    g.fillAll(Colour(0xff121c2e)); auto area = lanes();
    Font logo = Font(cinzel).withHeight(32.0f).boldened().withExtraKerningFactor(.12f); g.setFont(logo);
    g.setGradientFill(ColourGradient(Colour(0xfffbe7b0),0,8,Colour(0xffb8862f),0,44,false)); g.drawText("SCORE CONDUCTOR",14,4,520,40,Justification::centredLeft);
    g.setFont(Font(14.0f));
    std::unique_ptr<ScopedLock> sl; if (p.recording) sl = std::make_unique<ScopedLock>(p.lock);
    const int rows = (int)p.tracks.size()+1, h = jmax(8,rowHeight()); const double end = songEnd(), from = hbar.getCurrentRangeStart(), span = jmax(1.0, hbar.getCurrentRangeSize());
    const int x0 = area.getX()+140, width = area.getWidth()-140;
    auto xOf = [&](double beat){ return (float)(x0 + (beat-from)/span*width); };
    if (!p.tracks.empty()) { double secs = end*60/p.set.bpm, now = p.pos*60/p.set.bpm; auto t = [](double v){ return String((int)v/60) + ":" + String((int)v%60).paddedLeft('0',2); };
      g.setColour(Colours::white); g.drawText(t(std::min(now,secs)) + " / " + t(secs) + "   |   " + String((int)std::ceil(end/p.set.beats)) + " bars", getWidth()-280, 12, 266, 24, Justification::centredRight); }
    // bar ruler
    const int every = jmax(1, (int)std::ceil(span/p.set.beats/(width/36.0)));
    g.setColour(Colour(0xff9fadc4)); for (int b = (int)(from/p.set.beats); b*p.set.beats <= from+span; b += 1) if (b % every == 0 && xOf(b*p.set.beats) >= x0) g.drawText(String(b+1), (int)xOf(b*p.set.beats)+2, area.getY(), 40, 16, Justification::left);
    Graphics::ScopedSaveState save_(g); g.reduceClipRegion(view());
    for (int r = 0; r < rows; ++r) { Rectangle<int> lane(area.getX(), view().getY()+r*h-(int)vbar.getCurrentRangeStart(), area.getWidth(), h-2);
      if (!lane.intersects(view())) continue;
      const auto& notes = r == 0 ? p.melody : p.tracks[(size_t)r-1].notes; bool on = r == 0 || p.tracks[(size_t)r-1].on;
      auto col = Colour::fromHSV(std::fmod(r*.083f,1.f), .55f, .9f, 1.f);
      g.setColour(Colour(0xff1c2a44)); g.fillRect(lane); auto head = lane.removeFromLeft(140);
      g.setColour(on ? col : Colours::grey); g.drawText(r == 0 ? String("Main melody") : p.tracks[(size_t)r-1].name + (on ? "" : " (muted)"), head.reduced(6,0), Justification::centredLeft);
      int lo = 127, hi = 0; for (auto& n : notes) { lo = jmin(lo,n.pitch); hi = jmax(hi,n.pitch); }
      Graphics::ScopedSaveState clip_(g); g.reduceClipRegion(lane);
      g.setColour(Colour(0x22ffffff)); for (int b = (int)(from/p.set.beats); b*p.set.beats <= from+span; b += every) g.fillRect(xOf(b*p.set.beats), (float)lane.getY(), 1.f, (float)lane.getHeight());
      const float nh = jlimit(2.f, 12.f, (lane.getHeight()-6.f)/jmax(1,hi-lo+1));
      g.setColour(on ? col : Colours::grey);
      for (auto& n : notes) if (n.start+n.len >= from && n.start <= from+span)
        g.fillRect(xOf(n.start), lane.getBottom()-3-nh - (n.pitch-lo)/(float)jmax(1,hi-lo)*(lane.getHeight()-6-nh), jmax(2.f,(float)(n.len/span*width)-1), nh);
      if (p.playing) { g.setColour(Colours::white); g.fillRect(xOf(p.pos), (float)lane.getY(), 1.f, (float)lane.getHeight()); } } }
  void resized() override {
    auto a = getLocalBounds().reduced(10); a.removeFromTop(42);
    auto row = [&](std::initializer_list<Component*> list){ auto caps = a.removeFromTop(18); auto r = a.removeFromTop(32); a.removeFromTop(4); int w = r.getWidth()/(int)list.size();
      for (Component* c : list) { auto cap = caps.removeFromLeft(w); for (size_t i = 0; i < captions.size(); ++i) if (captions[i].first == c) captionLabels[i]->setBounds(cap); c->setBounds(r.removeFromLeft(w).reduced(3,0)); } };
    row({&style,&scale,&tonic,&meter,&density,&bpm}); row({&length,&bars,&vol,&zoomX,&zoomY,&font});
    a.removeFromTop(4); auto t = a.removeFromTop(34);
    for (Component* c : std::initializer_list<Component*>{&back,&play,&stop,&rec}) c->setBounds(t.removeFromLeft(44).reduced(9,5));
    t.removeFromLeft(12); int w = t.getWidth()/7; for (Component* c : std::initializer_list<Component*>{&open,&go,&save,&drag,&clear,&human,&intro}) c->setBounds(t.removeFromLeft(w).reduced(3,0));
    status.setBounds(a.removeFromTop(26));
    auto k = a.removeFromBottom(kbHeight()); kb.setBounds(k);
    // white keys stretch with the window: C1..C7 is 43 white keys
    kb.setAvailableRange(36,96); kb.setKeyWidth(jmax(12.f, k.getWidth()/36.f)); kb.setScrollButtonsVisible(false);
    auto v = view(); hbar.setBounds(v.getX()+140, v.getBottom()+1, v.getWidth()-140, 12); vbar.setBounds(v.getRight()+2, v.getY(), 14, v.getHeight()); updateView(); }
};
AudioProcessorEditor* Processor::createEditor() { return new Editor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor(); }
