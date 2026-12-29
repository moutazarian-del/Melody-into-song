#include <JuceHeader.h>
#include "Engine.h"
using namespace juce;

// Built-in preview synth (additive voices + noise drums). Use your own instruments for final sound.
struct Voice { double phase = 0, inc = 0; float amp = 0, env = 0; int left = 0, program = 0; bool drum = false; int key = 0; };

class Processor : public AudioProcessor {
public:
  Processor() : AudioProcessor(BusesProperties().withOutput("Out", AudioChannelSet::stereo(), true)) {}
  Settings set; std::vector<Note> melody; std::vector<Track> tracks; CriticalSection lock;
  MidiKeyboardState keys; std::atomic<bool> playing{false}, recording{false};
  bool wasPlaying = false; double pos = 0, rate = 44100, recPos = 0; std::map<int,std::pair<double,int>> held; std::vector<Voice> voices; Random rnd;

  void prepareToPlay(double sr, int) override { rate = sr; voices.reserve(256); }
  void releaseResources() override {}
  void processBlock(AudioBuffer<float>& audio, MidiBuffer& midi) override {
    audio.clear(); keys.processNextMidiBuffer(midi, 0, audio.getNumSamples(), true);
    MidiBuffer out; const ScopedTryLock sl(lock);
    double step = set.bpm/60.0/rate*audio.getNumSamples();
    for (const auto meta : midi) { auto m = meta.getMessage(); int n = m.getNoteNumber();
      if (m.isNoteOn()) { start(n, m.getVelocity(), .5, 0, false); if (recording) held[n] = {recPos, m.getVelocity()}; }
      if (m.isNoteOff() && sl.isLocked()) { for (auto& v : voices) if (v.key == n && !v.drum) v.left = 0;
        auto it = held.find(n); if (it != held.end()) { melody.push_back({it->second.first, std::max(.1, recPos-it->second.first), n, it->second.second}); held.erase(it); } } }
    if (recording) recPos += step;
    if (playing && sl.isLocked()) { int ch = 0; bool any = false;
      for (auto& t : tracks) { ch = ch % 16 + 1; if (ch == 10) ++ch; int c = t.drums ? 10 : ch;
        for (auto& n : t.notes) { if (n.start + n.len >= pos) any = true; if (!t.on) continue;
          if (n.start >= pos && n.start < pos+step) {
            if (!t.drums) out.addEvent(MidiMessage::pitchWheel(c, n.quarter ? 6144 : 8192), 0);
            out.addEvent(MidiMessage::noteOn(c, n.pitch, (uint8)n.vel), 0);
            start(n.pitch - (n.quarter ? .5 : 0), n.vel, n.len*60/set.bpm, t.program, t.drums); }
          if (n.start+n.len >= pos && n.start+n.len < pos+step) out.addEvent(MidiMessage::noteOff(c, n.pitch), 0); } }
      pos += step; if (!any) playing = false; }
    if (!playing && wasPlaying) for (int c = 1; c <= 16; ++c) out.addEvent(MidiMessage::allNotesOff(c), 0);
    wasPlaying = playing; render(audio); midi.swapWith(out); }
  void start(double pitch, int vel, double seconds, int program, bool drum) {
    if (voices.size() >= 250) return;
    double hz = drum ? (pitch < 46 ? 60 + (pitch-36)*12 : 0) : 440*std::pow(2.0,(pitch-69)/12);
    voices.push_back({0, hz/rate, vel/127.f*.1f, 0, (int)((drum ? .12 : seconds)*rate), program, drum, (int)pitch}); }
  void render(AudioBuffer<float>& a) {
    for (auto& v : voices) for (int i = 0; i < a.getNumSamples(); ++i) {
      bool bowed = v.program >= 40 && v.program < 72;
      float target = v.left-- > 0 ? 1.f : 0.f; v.env += (target - v.env) * (target > 0 ? (bowed ? .001f : .02f) : .0008f);
      float w = 0; double p = v.phase * MathConstants<double>::twoPi;
      if (v.inc == 0) w = rnd.nextFloat()*2-1;
      else for (int h = 1; h <= (v.drum ? 1 : bowed ? 6 : 3); ++h) w += (float)std::sin(p*h)/(float)(bowed ? h : h*h);
      v.phase += v.inc; v.phase -= std::floor(v.phase);
      float s = w*v.amp*v.env; for (int c = 0; c < a.getNumChannels(); ++c) a.addSample(c,i,s); }
    voices.erase(std::remove_if(voices.begin(), voices.end(), [](const Voice& v){ return v.left <= 0 && v.env < .001f; }), voices.end()); }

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
  const String getName() const override { return "Muwazzi Arranger"; }
  bool acceptsMidi() const override { return true; } bool producesMidi() const override { return true; }
  double getTailLengthSeconds() const override { return 1; }
  int getNumPrograms() override { return 1; } int getCurrentProgram() override { return 0; }
  void setCurrentProgram(int) override {} const String getProgramName(int) override { return {}; } void changeProgramName(int, const String&) override {}
  void getStateInformation(MemoryBlock& d) override { MemoryOutputStream o(d,false);
    for (int v : {set.style,set.scale,set.tonic,set.beats,set.density}) o.writeInt(v);
    o.writeDouble(set.bpm); toMidi(false).writeTo(o); }
  void setStateInformation(const void* data, int size) override { MemoryInputStream in(data,(size_t)size,false);
    set.style = in.readInt(); set.scale = in.readInt(); set.tonic = in.readInt(); set.beats = in.readInt(); set.density = in.readInt(); double bpm = in.readDouble();
    TemporaryFile tmp(".mid"); { FileOutputStream o(tmp.getFile()); o.writeFromInputStream(in,-1); } load(tmp.getFile()); set.bpm = bpm; generate(); }
};

class Editor : public AudioProcessorEditor, public FileDragAndDropTarget, public DragAndDropContainer, Timer {
public:
  Processor& p; MidiKeyboardComponent kb; ComboBox style, scale, tonic, meter, density; Slider bpm;
  TextButton open{"Import MIDI / Audio"}, rec{"Record"}, go{"ARRANGE"}, play{"Play"}, save{"Export MIDI"}, drag{"Drag to DAW"}, clear{"Clear"};
  ToggleButton human{"Humanize"}, intro{"Intro"}; Label status; std::unique_ptr<FileChooser> chooser;
  Editor(Processor& pr) : AudioProcessorEditor(pr), p(pr), kb(pr.keys, MidiKeyboardComponent::horizontalKeyboard) {
    for (auto& s : styles) style.addItem(s.name, style.getNumItems()+1);
    for (auto& s : scales) scale.addItem(s.first, scale.getNumItems()+1);
    tonic.addItem("Auto key",1); int i = 2; for (auto* n : {"C","C#","D","Eb","E","F","F#","G","Ab","A","Bb","B"}) tonic.addItem(n,i++);
    meter.addItemList({"2/4","3/4","4/4"},1); density.addItemList({"Simple","Rich","Full"},1);
    style.setSelectedItemIndex(p.set.style); scale.setSelectedItemIndex(p.set.scale); tonic.setSelectedItemIndex(p.set.tonic+1);
    meter.setSelectedItemIndex(p.set.beats-2); density.setSelectedItemIndex(p.set.density);
    bpm.setRange(40,220,1); bpm.setValue(p.set.bpm); bpm.setSliderStyle(Slider::IncDecButtons); bpm.setTextValueSuffix(" BPM");
    human.setToggleState(p.set.humanize, dontSendNotification); intro.setToggleState(p.set.intro, dontSendNotification);
    for (Component* c : std::initializer_list<Component*>{&style,&scale,&tonic,&meter,&density,&bpm,&open,&rec,&go,&play,&save,&drag,&clear,&human,&intro,&status,&kb}) addAndMakeVisible(c);
    go.setColour(TextButton::buttonColourId, Colour(0xffc28a2c));
    status.setText("Drop a MIDI, WAV or MP3 file here, or press Record and play.", dontSendNotification);
    go.onClick = [this]{ read(); p.playing = false; p.generate(); status.setText(p.tracks.empty() ? "Add a melody first." : String((int)p.tracks.size())+" tracks created.", dontSendNotification); };
    play.onClick = [this]{ read(); bool on = !p.playing; p.pos = 0; p.playing = on; };
    rec.onClick = [this]{ read(); const ScopedLock sl(p.lock); if (!p.recording) { p.melody.clear(); p.tracks.clear(); p.held.clear(); p.recPos = 0; } p.recording = !p.recording; };
    clear.onClick = [this]{ p.playing = false; const ScopedLock sl(p.lock); p.melody.clear(); p.tracks.clear(); };
    open.onClick = [this]{ chooser = std::make_unique<FileChooser>("Import", File(), "*.mid;*.midi;*.wav;*.mp3;*.aif");
      chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this](const FileChooser& f){ if (f.getResult().existsAsFile()) import(f.getResult()); }); };
    save.onClick = [this]{ chooser = std::make_unique<FileChooser>("Export", File::getSpecialLocation(File::userDocumentsDirectory).getChildFile("arrangement.mid"), "*.mid");
      chooser->launchAsync(FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this](const FileChooser& f){ if (f.getResult() != File()) write(f.getResult()); }); };
    drag.addMouseListener(this,false);
    setResizable(true,true); setResizeLimits(800,520,1800,1200); setSize(960,640); startTimerHz(20); }
  ~Editor() override { drag.removeMouseListener(this); }
  void mouseDrag(const MouseEvent& e) override { if (e.originalComponent == &drag && !p.tracks.empty() && !isDragAndDropActive()) {
    auto f = File::getSpecialLocation(File::tempDirectory).getChildFile("Muwazzi_arrangement.mid"); write(f); performExternalDragDropOfFiles({f.getFullPathName()}, false); } }
  void write(const File& f) { f.deleteFile(); FileOutputStream o(f); if (o.openedOk()) p.toMidi(true).writeTo(o); }
  void read() { p.set = {style.getSelectedItemIndex(), scale.getSelectedItemIndex(), tonic.getSelectedItemIndex()-1, meter.getSelectedItemIndex()+2, density.getSelectedItemIndex(), bpm.getValue(), human.getToggleState(), intro.getToggleState()}; }
  void import(const File& f) { read(); p.playing = false; status.setText(p.load(f), dontSendNotification); bpm.setValue(p.set.bpm); }
  bool isInterestedInFileDrag(const StringArray&) override { return true; }
  void filesDropped(const StringArray& f, int, int) override { import(File(f[0])); }
  void timerCallback() override { rec.setButtonText(p.recording ? "Stop Rec" : "Record"); play.setButtonText(p.playing ? "Stop" : "Play"); repaint(lanes()); }
  Rectangle<int> lanes() const { return {10,130,getWidth()-20,getHeight()-220}; }
  void mouseDown(const MouseEvent& e) override { if (e.originalComponent != this || !lanes().contains(e.getPosition()) || p.tracks.empty()) return;
    int row = (e.y-lanes().getY())*((int)p.tracks.size()+1)/lanes().getHeight()-1;
    if (row >= 0 && row < (int)p.tracks.size() && e.x < 150) p.tracks[(size_t)row].on = !p.tracks[(size_t)row].on; }
  void paint(Graphics& g) override {
    g.fillAll(Colour(0xff121c2e)); auto area = lanes(); const ScopedLock sl(p.lock);
    int rows = (int)p.tracks.size()+1, h = area.getHeight()/rows; double end = 16;
    for (auto& n : p.melody) end = std::max(end, n.start+n.len);
    for (auto& t : p.tracks) for (auto& n : t.notes) end = std::max(end, n.start+n.len);
    for (int r = 0; r < rows; ++r) { Rectangle<int> lane(area.getX(), area.getY()+r*h, area.getWidth(), h-2);
      g.setColour(Colour(0xff1c2a44)); g.fillRect(lane); auto head = lane.removeFromLeft(140);
      auto col = Colour::fromHSV(r*.083f, .55f, .9f, 1.f); bool on = r == 0 || p.tracks[(size_t)r-1].on;
      g.setColour(on ? col : Colours::grey); g.drawText(r == 0 ? String("Main melody") : p.tracks[(size_t)r-1].name + (on ? "" : " (muted)"), head.reduced(6,0), Justification::centredLeft);
      for (auto& n : r == 0 ? p.melody : p.tracks[(size_t)r-1].notes)
        g.fillRect((float)(lane.getX()+n.start/end*lane.getWidth()), lane.getBottom()-3-(n.pitch%48)/48.f*(lane.getHeight()-6), std::max(2.f,(float)(n.len/end*lane.getWidth())-1), 2.5f);
      if (p.playing) { g.setColour(Colours::white); g.fillRect((float)(lane.getX()+p.pos/end*lane.getWidth()), (float)lane.getY(), 1.f, (float)lane.getHeight()); } } }
  void resized() override {
    auto a = getLocalBounds().reduced(10); auto r1 = a.removeFromTop(34); a.removeFromTop(6); auto r2 = a.removeFromTop(34); a.removeFromTop(4);
    int w = r1.getWidth()/6; for (Component* c : std::initializer_list<Component*>{&style,&scale,&tonic,&meter,&density,&bpm}) c->setBounds(r1.removeFromLeft(w).reduced(3,0));
    w = r2.getWidth()/9; for (Component* c : std::initializer_list<Component*>{&open,&rec,&clear,&go,&play,&save,&drag,&human,&intro}) c->setBounds(r2.removeFromLeft(w).reduced(3,0));
    status.setBounds(a.removeFromTop(30)); kb.setBounds(a.removeFromBottom(75)); }
};
AudioProcessorEditor* Processor::createEditor() { return new Editor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor(); }
