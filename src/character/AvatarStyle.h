#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <sstream>
#include <tuple>
#include <array>

// Optional modern-avatar layers. Append choices at the end for old favorites.
struct AvatarStyle {
    int nose=0, cheeks=0, marks=0, side=0, splitEyes=0, pupil=0, mood=0, browLift=0;
    int dye=0, locks=0, fringe=0, crest=0, collar=0, belt=0, wristL=0, wristR=0;
    int cuffL=0, cuffR=0, fabric=0, pattern=0, shine=0, wings=0, earrings=0;
    int gaze=0, irisSize=0, lips=0, browWidth=0, markX=0, markY=0, mask=0;
    int sleevesL=0, sleevesR=0, extension=0;
    int outer=0, arms=0, lower=0, gaiters=0, cut=0;
    int irisDesign=0, moustache=0, beard=0, glasses=0;
    int jawWidth=0, chinShape=0, cheekFill=0, noseSize=0, eyeSpacing=0;
    int bellyDepth=0, browAngle=0, browWeight=0, beardLength=0, customBeard=0;
    glm::u8vec3 beardColour{0,0,0};
    glm::u8vec3 facialTone(glm::u8vec3 hair) const { return customBeard ? beardColour : hair; }
    int hairline=0, temples=0, ears=0, gloves=0;
    std::array<int,3> tintOn{};
    std::array<glm::u8vec3,3> tintRGB{{{55,37,32},{186,115,79},{235,191,143}}};
    // Move only the front hairline, with a separate falloff at the temples.
    float hairRise(glm::vec3 local) const {
        float edge=glm::smoothstep(.12f,.34f,std::abs(local.x));
        float front=glm::smoothstep(-.24f,-.02f,local.z);
        float band=glm::smoothstep(-.12f,.12f,local.y)*(1-glm::smoothstep(.38f,.69f,local.y));
        return front*band*(.055f*hairline+.043f*temples*edge);
    }
    int moustache3D=0, beard3D=0;
    int suit=0, jacket=0, noTie=0; // jacket: buttoned, open, off
    glm::u8vec3 coat{28,44,47}, trousers{27,37,42}, shirt{183,218,220}, tie{16,19,26};
    int rightLeg=0; // zero links both sides, otherwise one plus the legwear index
    glm::u8vec3 rightLegColour{50,44,67};
    glm::u8vec3 iris{255,161,58}, accent{255,69,58}, second{57,198,211}, ink{123,50,74};
    glm::u8vec3 cloth{44,47,78}, trim{241,183,62}, metal{192,208,225};
    auto choices() const {
        return std::tie(nose, cheeks, marks, side, splitEyes, pupil, mood, browLift,
                        dye, locks, fringe, crest, collar, belt, wristL, wristR,
                        cuffL, cuffR, fabric, pattern, shine, wings, earrings,
                        gaze, irisSize, lips, browWidth, markX, markY, mask, sleevesL, sleevesR, extension, rightLeg,
                        outer, arms, lower, gaiters, cut, suit, jacket, noTie, irisDesign, moustache, beard, glasses, moustache3D, beard3D,
                        jawWidth, chinShape, cheekFill, noseSize, eyeSpacing,
                        bellyDepth,browAngle,browWeight,beardLength,customBeard,beardColour.r,beardColour.g,beardColour.b);
    }
    bool operator==(const AvatarStyle& o) const {
        return ears==o.ears && gloves==o.gloves && hairline==o.hairline && temples==o.temples && tintOn==o.tintOn && tintRGB==o.tintRGB &&
               choices()==o.choices() && coat==o.coat && trousers==o.trousers && shirt==o.shirt && tie==o.tie &&
                rightLegColour==o.rightLegColour && iris==o.iris && accent==o.accent && second==o.second &&
               ink==o.ink && cloth==o.cloth && trim==o.trim && metal==o.metal;
    }
    void write(std::ostream& out) const {
        out << "look_style=";
        std::apply([&](auto... n){ ((out << int(n) << ' '), ...); }, choices());
        out << hairline << ' ' << temples;
        for (int i=0;i<3;i++) {
            out << ' ' << tintOn[i];
            for (int j=0;j<3;j++) out << ' ' << int(tintRGB[i][j]);
        }
        out << ' ' << ears << ' ' << gloves << '\n';
    }
    void read(const std::string& value) {
        std::istringstream in(value);
        auto take = [&](int& v, int limit) { int n; v = (in >> n) ? std::clamp(n,0,limit) : 0; };
        take(nose,6); take(cheeks,3); take(marks,5); take(side,2); take(splitEyes,1);
        take(pupil,3); take(mood,5); take(browLift,4); take(dye,5); take(locks,4);
        take(fringe,3); take(crest,4); take(collar,3); take(belt,2);
        take(wristL,3); take(wristR,3); take(cuffL,3); take(cuffR,3);
        take(fabric,3); take(pattern,4); take(shine,1); take(wings,4); take(earrings,3);
        take(gaze,4); take(irisSize,2); take(lips,2); take(browWidth,2);
        take(markX,4); take(markY,4); take(mask,2);
        take(sleevesL,2); take(sleevesR,2); take(extension,3); take(rightLeg,9);
        take(outer,12); take(arms,3); take(lower,10); take(gaiters,3); take(cut,15);
        take(suit,1); take(jacket,2); take(noTie,1); take(irisDesign,9);
        take(moustache,3); take(beard,5); take(glasses,3); take(moustache3D,1); take(beard3D,2);
        for (int* field : {&jawWidth,&chinShape,&cheekFill,&noseSize,&eyeSpacing,&bellyDepth}) {
            int n;
            *field=(in>>n) ? std::clamp(n,-2,2) : 0;
        }
        take(browAngle,4); take(browWeight,2); take(beardLength,3); take(customBeard,1);
        for (int i=0;i<3;i++) { int channel; take(channel,255); beardColour[i]=static_cast<unsigned char>(channel); }
        int rise=0;
        hairline=(in>>rise)?std::clamp(rise,-2,2):0;
        take(temples,4);
        tintRGB=AvatarStyle{}.tintRGB;
        for (int i=0;i<3;i++) {
            take(tintOn[i],1);
            for (int j=0;j<3;j++) {
                int channel;
                if (in>>channel) tintRGB[i][j]=static_cast<unsigned char>(std::clamp(channel,0,255));
            }
        }
        take(ears,2); take(gloves,1);
    }
};
