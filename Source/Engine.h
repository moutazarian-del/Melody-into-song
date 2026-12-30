#pragma once
#include <JuceHeader.h>
struct Note { double start, len; int pitch, vel; bool quarter = false; };
struct Track { juce::String name; int program; bool drums; std::vector<Note> notes; bool on = true; };
struct Settings { int style = 0, scale = 0, tonic = -1, beats = 4, density = 1; double bpm = 100; bool humanize = true, intro = true; int length = 96; };

// role: M melody, D double, C counter, P pad, A arpeggio, B bass, H chord hits, F fanfare, T tremolo, R rhythm
struct Part { const char* name; int program; char role; int low; };
struct Style { const char* name; int rhythm; std::vector<Part> parts; };
static const std::vector<Style> styles {
 {"Symphony Orchestra",0,{{"Violins I",48,'M',67},{"Violins II",48,'C',55},{"Violas",41,'A',52},{"Cellos",42,'P',43},{"Basses",43,'B',31},{"Flutes",73,'D',72},{"Oboes",68,'D',64},{"Clarinets",71,'P',55},{"Horns",60,'P',48},{"Trumpets",56,'F',60},{"Trombones",57,'F',48},{"Timpani",47,'B',40}}},
 {"Chamber Orchestra",0,{{"Flute",73,'M',72},{"Clarinet",71,'C',60},{"Horn",60,'P',52},{"Violas",41,'A',52},{"Cello",42,'B',36}}},
 {"String Ensemble",0,{{"Violin I",40,'M',67},{"Violin II",40,'C',57},{"Viola",41,'A',50},{"Cello",42,'P',43},{"Bass",43,'B',31}}},
 {"Song with Orchestra",1,{{"Lead",65,'M',60},{"Piano",0,'A',52},{"Strings",48,'P',55},{"Horns",60,'P',48},{"Brass",61,'F',55},{"Bass",33,'B',31},{"Drums",0,'R',0}}},
 {"Piano Sonata",0,{{"Right Hand",0,'M',67},{"Left Hand",0,'A',45}}},
 {"Modern Pop",1,{{"Lead",80,'M',64},{"E-Piano",4,'H',55},{"Pad",89,'P',52},{"Pluck",45,'A',64},{"Bass",38,'B',31},{"Drums",0,'R',0}}},
 {"Arabic Modern Pop",2,{{"Lead",65,'M',60},{"Strings",48,'D',67},{"Qanun",15,'T',60},{"Keys",4,'H',52},{"Bass",33,'B',31},{"Percussion",0,'R',0}}},
 {"Arabic Classic (Tarab)",3,{{"Violins",48,'M',60},{"Nay",77,'D',72},{"Qanun",15,'T',64},{"Oud",24,'H',45},{"Cellos",42,'D',43},{"Bass",43,'B',31},{"Percussion",0,'R',0}}},
 {"Arabic Saidi",4,{{"Mizmar",111,'M',64},{"Strings",48,'D',60},{"Accordion",21,'H',52},{"Bass",33,'B',31},{"Percussion",0,'R',0}}},
 {"Emotional Film Score",0,{{"Cello Solo",42,'M',48},{"Piano",0,'A',55},{"Strings",48,'P',52},{"Horns",60,'C',48},{"Basses",43,'B',31}}},
 {"Baroque",0,{{"Oboe",68,'M',67},{"Violins",48,'C',57},{"Harpsichord",6,'A',52},{"Cello",42,'B',36}}},
 {"Grand March",10,{{"Trumpets",56,'M',62},{"Horns",60,'H',50},{"Trombones",57,'P',45},{"Tuba",58,'B',29},{"Drums",0,'R',0}}},
 {"Waltz",11,{{"Violins",48,'M',64},{"Clarinet",71,'C',57},{"Piano",0,'H',52},{"Bass",43,'B',31},{"Drums",0,'R',0}}},
 {"Romantic Ballad",1,{{"Lead",73,'M',64},{"Piano",0,'A',52},{"Strings",48,'P',55},{"Bass",33,'B',31},{"Drums",0,'R',0}}},
 {"Jazz Quartet",6,{{"Sax",66,'M',58},{"Piano",0,'H',52},{"Double Bass",32,'B',31},{"Drums",0,'R',0}}},
 {"Bossa Nova",7,{{"Flute",73,'M',67},{"Nylon Guitar",24,'H',48},{"Bass",33,'B',31},{"Percussion",0,'R',0}}},
 {"Electronic / House",9,{{"Synth Lead",81,'M',64},{"Pluck",45,'A',62},{"Pad",90,'P',52},{"Synth Bass",38,'B',31},{"Drums",0,'R',0}}},
 {"Khaleeji",8,{{"Violins",48,'M',60},{"Nay",77,'D',72},{"Oud",24,'H',45},{"Bass",33,'B',31},{"Percussion",0,'R',0}}},
 {"Dabke",4,{{"Mijwiz",109,'M',62},{"Accordion",21,'D',55},{"Buzuq",25,'T',57},{"Bass",33,'B',31},{"Percussion",0,'R',0}}},
 {"Andalusian Muwashah",3,{{"Violins",48,'M',60},{"Qanun",15,'A',60},{"Oud",24,'D',48},{"Cello",42,'B',36},{"Percussion",0,'R',0}}},
 {"Cinematic Epic",5,{{"Horns",60,'M',53},{"Violins",48,'A',60},{"Choir",52,'P',55},{"Brass",61,'F',48},{"Low Strings",43,'B',31},{"Taiko",0,'R',0}}}};
static const std::vector<std::pair<const char*, std::vector<double>>> scales {
 {"Major / Ajam",{0,2,4,5,7,9,11}},{"Natural Minor",{0,2,3,5,7,8,10}},{"Nahawand",{0,2,3,5,7,8,11}},{"Kurd",{0,1,3,5,7,8,10}},
 {"Hijaz",{0,1,4,5,7,8,10}},{"Rast",{0,2,3.5,5,7,9,10.5}},{"Bayati",{0,1.5,3,5,7,8,10}},{"Saba",{0,1.5,3,4,7,8,10}},{"Sikah",{0,1.5,3.5,5.5,7,8.5,10.5}}};

inline std::vector<Track> arrange(const std::vector<Note>& mel, const Settings& s) {
  std::vector<Track> out; if (mel.empty()) return out;
  const auto& sc = scales[(size_t)s.scale].second; const auto& st = styles[(size_t)s.style];
  int tonic = s.tonic >= 0 ? s.tonic : mel.back().pitch % 12;
  auto rel = [&](int p){ return (p - tonic + 120) % 12; };
  const int B = s.beats; double first = std::floor(mel.front().start / B) * B, end = 0; int lowest = 127;
  for (auto& n : mel) { end = std::max(end, n.start - first + n.len); lowest = std::min(lowest, n.pitch); }
  const int phrase = std::max(1,(int)std::ceil(end / B));
  // Form: intro, theme, full, variation, climax ... then a two-bar ending. length 0 = melody only.
  const int lead = s.intro ? (s.length > 0 ? 4 : 2) : 0, tail = s.length > 0 ? 2 : 0;
  const int body = s.length > 0 ? std::max(phrase, s.length - lead - tail) : phrase;
  const int secLen = phrase >= 4 ? phrase : phrase * (int)std::ceil(4.0 / phrase);
  const int sections = (body + secLen - 1) / secLen;
  auto kindOf = [&](int i){ if (s.length == 0) return 1; if (i == sections-1 && sections > 1) return 3; return i % 4; };
  auto shiftDegrees = [&](int pitch, int by){ int n = (int)sc.size(), best = 0; double dist = 99;
    for (int i = 0; i < n; ++i) if (std::abs(sc[(size_t)i]-rel(pitch)) < dist) { dist = std::abs(sc[(size_t)i]-rel(pitch)); best = i; }
    int j = best + by; double target = sc[(size_t)(j % n)] + 12*(j/n);
    return pitch + (int)std::ceil(target) - (int)std::ceil(sc[(size_t)best]); };
  std::vector<Note> line;
  for (int i = 0; i < sections; ++i) for (int rep = 0; rep < secLen; rep += phrase) for (auto& n : mel) {
    double at = (i*secLen + rep)*(double)B + n.start - first; if (at >= body*(double)B) continue;
    Note m = n; m.start = at; m.len = std::min(n.len, body*(double)B - at);
    if (kindOf(i) == 2) m.pitch = shiftDegrees(n.pitch, 2);
    line.push_back(m); }
  const int bars = body;
  std::vector<std::vector<int>> chords;
  for (size_t i = 0; i < sc.size(); ++i) { double r = sc[i]; if (r != std::floor(r)) continue;
    std::vector<int> c {(int)r};
    for (int k : {2,4}) { double x = sc[(i+(size_t)k)%sc.size()]; if (x == std::floor(x) && (k == 2 || std::fmod(x-r+12,12.0) == 7)) c.push_back((int)x); }
    if (c.size() > 1) chords.push_back(c); }
  if (chords.empty()) chords.push_back({0,7});
  std::vector<std::vector<int>> prog; std::vector<int> prev = chords[0];
  for (int b = 0; b < bars; ++b) { double best = -1e9; std::vector<int> pick = chords[0];
    for (auto& c : chords) { double v = c[0]==0 ? .3 : (c[0]==5||c[0]==7) ? .2 : 0; if (c == prev) v -= .25;
      for (auto& n : line) { double w = std::min(n.start+n.len,(b+1.0)*B) - std::max(n.start,(double)b*B); if (w <= 0) continue;
        v += std::find(c.begin(),c.end(),rel(n.pitch)) != c.end() ? w : -.4*w; }
      if ((b==0 || b==bars-1) && c[0]==0) v += 2;
      if (v > best) { best = v; pick = c; } }
    prog.push_back(pick); prev = pick; }
  for (int i = 0; i < lead; ++i) prog.insert(prog.begin(), i == 0 && chords.size() > 3 ? chords[3] : chords[0]);
  if (tail) for (int i = 0; i < tail; ++i) prog.push_back(chords[0]);
  juce::Random rng(7);
  for (auto& p : st.parts) {
    Track t {p.name, p.program, p.role=='R', {}};
    auto add = [&](double at, int pitch, double len, int vel) {
      bool q = false;
      if (!t.drums) for (double d : sc) if (d != std::floor(d) && std::abs(rel(pitch)-d) == .5) { pitch += (int)(d+.5) - rel(pitch); q = true; break; }
      if (s.humanize) { vel += rng.nextInt(11)-5; at = std::max(0.0, at + (rng.nextDouble()-.5)*.02); }
      t.notes.push_back({at, len, juce::jlimit(0,127,pitch), juce::jlimit(1,127,vel), q}); };
    auto kindAt = [&](int bar){ if (bar < lead) return 0; return kindOf(std::min(sections-1,(bar-lead)/secLen)); };
    if (p.role=='M' || p.role=='D') { int shift = std::max(0,(p.low-lowest+11)/12)*12;
      for (auto& n : line) { int k = kindAt(lead + (int)(n.start/B));
        if (p.role=='D' && s.density < 2 && (k == 0 || (k == 1 && s.length == 0 && (int)(n.start/(B*4))%2 == 0))) continue;
        int v = p.role=='M' ? n.vel : n.vel*2/3; if (k == 2 && p.role=='M') v = v*3/4; if (k == 3) v += 12;
        add(n.start + lead*B, n.pitch+shift, n.len*.97, v); }
      if (tail) { int last = mel.back().pitch; last -= rel(last); add((lead+body)*(double)B, last+shift, tail*B*.95, 70); } }
    else for (int b = 0; b < (int)prog.size(); ++b) {
      double at = b*B; auto& c = prog[(size_t)b]; const bool ending = b >= lead+body; const int k = ending ? 1 : kindAt(b);
      int sec = k == 3 || (s.length == 0 && (b/8)%2 == 1); int dyn = k == 3 ? 16 : k == 0 ? -10 : k == 1 ? 4 : -4;
      // thinner texture in quiet sections
      if (s.length > 0 && s.density < 2 && !ending) {
        if (k == 0 && (p.role=='F' || p.role=='C' || p.role=='T' || p.role=='H' || (p.role=='R' && b < lead))) continue;
        if (k == 2 && (p.role=='F' || p.role=='R')) continue; }
      if (ending) { if (b == lead+body && p.role != 'R') { auto low = [&](int r){ int n = (tonic+r)%12; while (n < p.low) n += 12; return n; };
          if (p.role=='B') add(at, low(0), tail*B*.95, 80); else for (int r : c) add(at, low(r), tail*B*.95, 62); }
        else if (b == lead+body) add(at, 49, 1, 100);
        continue; }
      auto fit = [&](int r){ int n = (tonic+r)%12; while (n < p.low) n += 12; return n; };
      std::vector<int> tones; for (int r : c) tones.push_back(fit(r)); std::sort(tones.begin(), tones.end());
      int root = fit(c[0]), fifth = fit(c.back());
      auto hit = [&](double h, int pitch, double len, int vel){ if (h < B) add(at+h, pitch, len, vel+dyn); };
      if (p.role=='P') for (int n : tones) hit(0,n,B*.98,48);
      if (p.role=='C') { hit(0,tones[tones.size()>1],B*.5,58); hit(B*.5,tones[b%2 ? 0 : tones.size()-1],B*.5,55); }
      if (p.role=='A') { double step = s.density==2 ? .25 : s.density==1 ? .5 : 1; int order[] {0,1,2,1};
        for (double h = 0; h < B; h += step) hit(h, tones[(size_t)order[(int)(h/step)%4]%tones.size()], step*.9, 52); }
      if (p.role=='B') { hit(0,root,B*.45,80); hit(B*.5,fifth,B*.45,68); }
      if (p.role=='H') for (double h : {0.0,1.5,2.0,3.0}) for (int n : tones) hit(h,n,.4,h==0?66:52);
      if (p.role=='F' && (sec==1 || s.density==2) && b%2==1) for (int n : tones) hit(0,n,.9,68);
      if (p.role=='T' && (b%2==1 || s.density==2)) for (double h = 0; h < B; h += .25) hit(h,tones.back(),.2,42);
      if (p.role=='R') { // {beat, GM drum note}
        static const std::vector<std::pair<double,int>> r[] {
          {}, {{0,36},{1,38},{2,36},{2.5,36},{3,38}}, {{0,36},{.5,37},{1.5,37},{2,36},{3,37}},
          {{0,36},{1.5,37},{2,37},{3,36}}, {{0,36},{.5,37},{1.5,36},{2,36},{3,37}}, {{0,41},{.75,41},{1.5,41},{2,41},{2.5,45},{3,41},{3.5,45}},
          {{0,36},{1,42},{1.67,51},{2,51},{3,42},{3.67,51}}, {{0,36},{0,37},{.75,37},{1.5,36},{1.5,37},{2,36},{2.5,37},{3,37},{3.5,36}},
          {{0,36},{.75,36},{1.5,37},{2,36},{2.75,36},{3.5,37}}, {{0,36},{.5,42},{1,36},{1,39},{1.5,42},{2,36},{2.5,42},{3,36},{3,39},{3.5,42}},
          {{0,36},{.5,38},{1,38},{1.5,38},{2,36},{3,38},{3.5,38}}, {{0,36},{1,37},{2,37}}};
        for (auto& h : r[st.rhythm]) hit(h.first,h.second,.2,h.second==37?78:96);
        if (st.rhythm != 5 && st.rhythm < 8) for (double h = 0; h < B; h += s.density==2 ? .25 : .5) hit(h,st.rhythm==1?42:70,.1,40); } }
    out.push_back(std::move(t)); }
  return out; }

// Monophonic pitch tracker (YIN) for solo voice or a single instrument
inline std::vector<Note> audioToNotes(const juce::AudioBuffer<float>& in, double sr, double bpm) {
  int dec = std::max(1,(int)(sr/11025)); double rate = sr/dec;
  std::vector<float> x; for (int i = 0; i+dec <= in.getNumSamples(); i += dec) { float v = 0;
    for (int c = 0; c < in.getNumChannels(); ++c) for (int k = 0; k < dec; ++k) v += in.getSample(c,i+k);
    x.push_back(v/(float)(dec*in.getNumChannels())); }
  const int W = 512, hop = 128, maxLag = (int)(rate/70), minLag = (int)(rate/1000);
  std::vector<Note> out; int cur = -1, from = 0, f = 0, cand = -1, count = 0; float peak = 0;
  auto close = [&](int to){ double a = from*hop/rate*bpm/60, z = to*hop/rate*bpm/60;
    if (cur >= 0 && (to-from)*hop/rate > .08) out.push_back({a, z-a, cur, juce::jlimit(30,120,(int)(peak*400))}); };
  std::vector<double> d((size_t)maxLag+1);
  for (size_t pos = 0; pos + W + (size_t)maxLag < x.size(); pos += hop, ++f) {
    float rms = 0; for (int i = 0; i < W; ++i) rms += x[pos+(size_t)i]*x[pos+(size_t)i]; rms = std::sqrt(rms/W);
    int note = -1;
    if (rms > .01f) { double sum = 0; int found = -1;
      for (int l = 1; l <= maxLag; ++l) { double e = 0; for (int i = 0; i < W; ++i) { double q = x[pos+(size_t)i]-x[pos+(size_t)(i+l)]; e += q*q; }
        sum += e; d[(size_t)l] = sum > 0 ? e*l/sum : 1; }
      for (int l = std::max(2,minLag); l < maxLag; ++l) if (d[(size_t)l] < .15 && d[(size_t)l] <= d[(size_t)l+1]) { found = l; break; }
      if (found > 0) { double a = d[(size_t)found-1], b = d[(size_t)found], c = d[(size_t)found+1], den = a-2*b+c;
        double lag = found + (den != 0 ? .5*(a-c)/den : 0); note = (int)std::lround(69+12*std::log2(rate/lag/440)); } }
    if (note == cand) ++count; else { cand = note; count = 1; }
    if (count == 3 && cand != cur) { close(f-2); cur = cand; from = f-2; peak = 0; }
    peak = std::max(peak,rms); }
  close(f); return out; }
