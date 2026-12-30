#pragma once
#include <QString>
#include <QStringList>
inline QString canonicalPlatform(QString s) {
    s = s.trimmed().toLower();
    s.remove(' '); s.remove('.'); s.remove('/'); s.remove('-');
    if (s == "pillednet") return "pilled";
    if (s == "bigolive") return "bigo";
    if (s == "nimotv") return "nimo";
    if (s == "retaketv") return "retake";
    if (s == "fc2live") return "fc2";
    if (s == "sooplive" || s == "afreecatv") return "soop";
    if (s == "vklive" || s == "vkvideo") return "vk";
    if (s == "twitter" || s == "twitterx") return "x";
    return s;
}
inline QStringList supportedPlatforms() {
    return {"youtube","twitch","kick","rumble","gettr","odysee","pilled","bigo",
            "instagram","facebook","nimo","retake","soop","fc2","bitchute","dlive",
            "x","vk","locals","loco","jaco","rooter","liveme","pumpfun","substack",
            "tiktok","dailymotion","restream","niconico","glimesh","gab"};
}
inline bool isKnownPlatform(const QString &s) {
    return supportedPlatforms().contains(canonicalPlatform(s));
}
inline bool hasNativeAdapter(const QString &s) {
    const auto p=canonicalPlatform(s);
    return p=="youtube" || p=="twitch" || p=="rumble";
}
