// Advice is display-only. Ask the existing planner once per order or
// selection, never on every camera or rain tick.
const Play::Hint& Play::recommendation() {
    static const Hint none{};
    if (!game || showing || tape || aiTurn() || handoff || overlay() || library || game->winner>=0) return none;
    auto& g=*game;
    auto& saved=guidanceCache;
    if (saved.match==&g && saved.history==g.history && saved.side==g.current &&
        saved.source==source && saved.mode==targetMode && saved.dice==dice && saved.amount==amountMode)
        return saved.hint;
    saved={&g,g.history,g.current,source,dice,amountMode,targetMode,{}};
    auto& hint=saved.hint;
    auto& order=hint.order;
    order=g.decideFor(2);
    const bool selecting=g.pendingRegion<0 && targeting();
    // Respect the origin, facility or special action the player chose.
    // Other suggested routes must come from the very same legal order list.
    if (selecting) {
        const Order kind=targetMode==recruitCommander?Order::Recruit:targetMode==useAirlift?Order::Airlift:
            targetMode==fireMissile?Order::Fire:targetMode>=buildMilitary && targetMode<=buildMissile?Order::Build:
            g.phase==Phase::Fortify?Order::Move:Order::Roll;
        auto matches=[&](Command c) {
            return c.order==kind && (source<0 || source==c.from) &&
                   (kind!=Order::Build || c.amount==int(targetMode-buildMilitary+1));
        };
        if (!matches(order)) {
            int best=INT_MIN;
            for (auto& choice:g.legalOrders(g.current)) {
                auto c=choice.command;
                if (!matches(c) || c.targetDistrict()<0) continue;
                int score=g.pressure(c.to,g.current)-g.cells[c.to].troops;
                if (c.from>=0) score+=g.cells[c.from].troops;
                if (score>best) {order=c;best=score;}
            }
            if (best==INT_MIN) {
                hint.action=cancelTarget;
                hint.text=L"Cancel selection";
                return hint;
            }
        }
    }
    // Quote exactly what a press will issue under the player's current settings.
    switch (order.order) {
    case Order::Deploy:order.amount=pressAmount(g.draft);break;
    case Order::AddNeutral:order.amount=pressAmount(std::min(g.draft,8-g.cells.at(order.to).troops));break;
    case Order::Move:case Order::Airlift:order.amount=pressAmount(g.cells.at(order.from).troops-1);break;
    case Order::Roll:order.amount=dice;break;
    default:break;
    }
    if (!g.validate(g.current,order)) {hint={};return hint;}
    auto name=[&](int i)->const std::wstring& {return g.board.districts.at(i).name;};
    const bool from=order.sourceDistrict()>=0 && source!=order.from;
    int district=from?order.from:order.targetDistrict();
    switch(order.order) {
    case Order::EndPhase:
        hint.action=nextPhase;
        hint.text=g.phase==Phase::Attack?L"Finish attacks":g.phase==Phase::Fortify?L"End turn":
                  g.phase==Phase::Neutral?L"Skip to draft":L"Begin attack";
        break;
    case Order::Trade:
        hint.action=tradeStars;hint.option=tradeMenu+order.amount;
        break;
    case Order::Build:
        hint.option=buildMilitary+order.amount-1;
        if (targetMode!=hint.option) hint.action=chooseFacility;
        break;
    case Order::Recruit:if (targetMode!=recruitCommander) hint.action=recruitCommander;break;
    case Order::Fire:if (targetMode!=fireMissile) hint.action=fireMissile;break;
    case Order::Airlift:if (targetMode!=useAirlift) hint.action=useAirlift;break;
    case Order::ArmPower:hint.action=commanderPower;break;
    case Order::CouncilFunds:hint.action=takeFunds;break;
    case Order::Outlaw:hint.action=outlawMenu+order.to;break;
    case Order::Offer:hint.action=offerDialog;break;
    case Order::Occupy:hint.action=occupation;break;
    case Order::Roll:
        hint.text=(from?L"Select ":L"Attack ")+name(district);
        break;
    case Order::Move:hint.text=(from?L"Move from ":L"Move to ")+name(district);break;
    case Order::Deploy:hint.text=L"Deploy to "+name(district);break;
    default:break;
    }
    if (!hint.action) hint.district=district;
    if (hint.text.empty()) hint.text=describeOrder(order,g.current);
    return hint;
}

bool Play::focusAction(UINT action) {
    if (!action && game && !choosingAction()) {
        for (const auto& b:buttons) if (b.action!=commanderInfo && b.action!=aiRecap) {action=b.action;break;}
    }
    if (!action) return false;
    for (int i=0;i<int(buttons.size());++i) if (buttons[i].action==action) {
        focus=i;pointer={-1,-1};
        InvalidateRect(window,nullptr,FALSE);
        return true;
    }
    return false;
}

std::wstring Play::confirmLabel(int district) const {
    if (!game) return L"Play";
    if (handoff) return L"Ready";
    if (focus>=0 || choosingAction()) return L"Confirm";
    if (district<0) return L"Focus";
    if (game->pendingRegion>=0) return L"Place hall";
    if (targetMode) return targetMode==recruitCommander?L"Recruit":targetMode<=buildMissile?L"Build":L"Select";
    switch (game->phase) {
    case Phase::Claim:return L"Claim";
    case Phase::CommandPost:return L"Place";
    case Phase::Placement:case Phase::Neutral:return L"Deploy";
    case Phase::Draft:return game->draft?L"Deploy":L"Inspect";
    case Phase::Attack:return source>=0 && targetHighlighted(district)?L"Attack":L"Select";
    case Phase::Fortify:return source>=0 && targetHighlighted(district)?L"Move":L"Select";
    default:return L"Select";
    }
}
