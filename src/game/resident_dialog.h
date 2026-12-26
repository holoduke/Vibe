#pragma once
#include "game/dialog.h"
#include "npc/community.h"
#include <optional>

namespace vibe::game::dialog {
inline std::optional<npc::town::Interaction> resident_action(const std::string& id) {
    using I=npc::town::Interaction;
    if (id=="hello") return I::Hello;
    if (id=="chat") return I::Chat;
    if (id=="help") return I::Help;
    if (id=="invite") return I::Invite;
    if (id=="leave") return I::Leave;
    if (id=="reject") return I::Reject;
    if (id=="cancel") return I::Cancel;
    return {};
}

inline Dialog resident_dialog(const npc::town::Contact& c) {
    const auto& p=c.person;
    const auto& b=c.bond;
    Dialog d;
    d.id="resident"; d.name=p.name; d.start="start";
    d.role=p.job+" / "+std::to_string(p.age);
    if (b.meetings) d.role+=b.trust>=3 ? " / Friend" : b.trust<=-2 ? " / Rival" : " / Acquaintance";
    Node start;
    start.id=d.start;
    start.say=c.issuer ? "Still need you to greet "+std::to_string(c.remaining)+" more. Can you do that?" :
        b.trust<0 ? "Last time didn't go so well. What is it?" :
        c.following ? "Where to next?" :
        b.helped && b.meetings%3==0 ? "My neighbours got your message. Thanks again!" :
        b.last==npc::town::Interaction::Leave ? "Good to see you again. Enjoyed our walk!" :
        b.last==npc::town::Interaction::Cancel ? "No worries about that favour." :
        b.meetings ? (p.outgoing ? "Hey, good to see you again!" : "Oh, hello again.") :
        c.reputation<0 ? "I've heard a few things about you. Be nice." :
        c.reputation>0 ? "You're the one helping people around here!" : "Hi, I'm "+p.name+".";
    start.choices.push_back({"Hello!",{},"hello"});
    start.choices.push_back({"How's your day?",{},"chat"});
    start.choices.push_back({"Anything I can do?",{},"request"});
    start.choices.push_back({"About us...",{},"plans"});
    d.nodes.push_back(start);
    auto reply=[&](std::string id,std::string say,Gesture gesture=Gesture::Talk) {
        Node n;
        n.id=id; n.say=say; n.gesture=gesture; n.end=true;
        d.nodes.push_back(n);
    };
    reply("hello",b.trust<0 ? "Let's start over." :
        c.busy && !c.issuer && c.counts ? (c.remaining==1 ? "I'll pass that on. That's everyone!" : "I'll pass that on. One more to go!") :
        "Take care!",Gesture::Wave);
    Node chat;
    chat.id="chat"; chat.gesture=Gesture::Talk;
    chat.say=!c.topic.empty() ? c.topic : b.meetings%2 ?
        "I finally have some time for "+p.hobby+" after work." :
        (p.outgoing ? "I'd love to meet more people who like " : "I prefer a quiet afternoon of ")+p.hobby+".";
    // (npc/lives.h: his goal, and the people he is something to)
    if (!c.aim.empty()) chat.choices.push_back({"What are you up to these days?",{},"aim"});
    if (!c.people.empty()) chat.choices.push_back({"Who do you spend your time with?",{},"people"});
    if (chat.choices.empty()) chat.end=true;
    else chat.choices.push_back({"Good to hear. See you!",{},"bye"});
    d.nodes.push_back(chat);
    if (!c.aim.empty()) reply("aim",c.aim);
    if (!c.people.empty()) reply("people",c.people);
    Node request;
    request.id="request";
    if (c.issuer) {
        request.say="Say hello to "+std::to_string(c.remaining)+" more people for me.";
        request.choices={{"I'm on it.",{},"bye"},{"I can't do it.",{},"cancel"}};
    } else if (c.busy || b.helped) {
        request.say=c.busy ? "Finish that other favour first." : "You've already helped me plenty.";
        request.end=true;
    } else {
        request.say=c.remaining==1 ? "Welcome someone for me? Just say hello to another resident." :
            "Help break the ice? Greet two different residents for me.";
        request.choices={{"Of course.",{},"help"},{"Maybe later.",{},"bye"}};
    }
    d.nodes.push_back(request);
    reply("help","Thanks! I'll hear about it when you're done.");
    reply("cancel","All right, I'll ask someone else.",Gesture::Shrug);
    Node plans;
    plans.id="plans"; plans.say="What's on your mind?";
    if (c.following) plans.choices.push_back({"Let's split up.",{},"leave"});
    else plans.choices.push_back({"Walk with me?",{},c.willing()?"invite":"decline"});
    plans.choices.push_back({"Leave me alone.",{},"reject"});
    plans.choices.push_back({"Never mind.",{},"bye"});
    d.nodes.push_back(plans);
    reply("invite","Sure. Let's walk. We can shop, take a seat or go for a drive.");
    reply("decline","Let's get to know each other first.",Gesture::Shrug);
    reply("leave","See you soon!",Gesture::Wave);
    reply("reject","Fine. I'll remember that.",Gesture::Shrug);
    reply("bye","See you around.",Gesture::Nod);
    return d;
}
}
