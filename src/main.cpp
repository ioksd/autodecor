#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/EditorPauseLayer.hpp>
#include <Geode/utils/string.hpp>
#include "decor.hpp"

using namespace geode::prelude;

struct Selection {
    std::vector<decor::Box> boxes;
    std::vector<decor::Spike> spikes;
    int editorLayer = 0;
};

// Читаем выделение в координатах строки уровня (их же понимает pasteObjects)
static Selection readSelection(EditorUI* ui) {
    std::vector<GameObject*> objects;
    if (ui->m_selectedObjects && ui->m_selectedObjects->count()) {
        for (auto obj : CCArrayExt<GameObject*>(ui->m_selectedObjects)) objects.push_back(obj);
    } else if (ui->m_selectedObject) {
        objects.push_back(ui->m_selectedObject);
    }

    Selection sel;
    for (auto obj : objects) {
        auto type = obj->getType();
        // склоны и пилы пропускаем
        if (type == GameObjectType::AnimatedHazard || type == GameObjectType::Slope)
            continue;

        std::string save = obj->getSaveString(ui->m_editorLayer);
        auto parts = utils::string::split(save, ",");
        float x = 0, y = 0;
        for (size_t i = 0; i + 1 < parts.size(); i += 2) {
            if (parts[i] == "2") x = utils::numFromString<float>(parts[i + 1]).unwrapOr(0.f);
            if (parts[i] == "3") y = utils::numFromString<float>(parts[i + 1]).unwrapOr(0.f);
        }
        auto rect = obj->getObjectRect();
        float cx = x + (rect.getMidX() - obj->getPositionX());
        float cy = y + (rect.getMidY() - obj->getPositionY());
        if (type == GameObjectType::Hazard) {
            int dir = static_cast<int>(std::lround(obj->getRotation() / 90.f));
            if (obj->isFlipY()) dir += 2;
            sel.spikes.push_back({cx, cy, ((dir % 4) + 4) % 4});
            sel.editorLayer = obj->m_editorLayer;
            continue;
        }
        sel.boxes.push_back({cx - rect.size.width / 2, cy - rect.size.height / 2,
                             cx + rect.size.width / 2, cy + rect.size.height / 2});
        sel.editorLayer = obj->m_editorLayer;
    }
    return sel;
}

static int firstChannel() {
    return static_cast<int>(Mod::get()->getSettingValue<int64_t>("first-color-channel"));
}

static void setupColors(LevelEditorLayer* lel) {
    auto manager = lel->m_effectManager;
    for (int i = 0; i < decor::PALETTES * decor::ColorCount; i++) {
        auto c = decor::palette(i / decor::ColorCount, i % decor::ColorCount);
        int id = firstChannel() + i;
        ccColor3B color = {c.r, c.g, c.b};
        if (auto action = manager->getColorAction(id)) {
            action->m_fromColor = color;
            action->m_toColor = color;
            action->m_blending = c.blend;
            action->m_fromOpacity = c.a;
        }
        ccHSVValue hsv{};
        lel->updateColor(color, 0.f, id, c.blend, c.a, hsv, 0, false, nullptr, 0, 0);
    }
}

static std::string toObjectString(std::vector<decor::Shape> const& shapes, int editorLayer) {
    auto objectID = Mod::get()->getSettingValue<int64_t>("fill-object-id");
    std::string out;
    for (auto const& s : shapes) {
        // 1 ID, 2/3 позиция, 6 поворот, 20 слой редактора, 21 цвет,
        // 24 Z-слой (3 = B1), 25 Z-порядок, 121 без касания, 128/129 масштаб X/Y
        out += fmt::format("1,{},2,{:.2f},3,{:.2f},6,{:.1f},20,{},21,{},24,3,25,{},121,1,128,{:.4f},129,{:.4f};",
            objectID, s.x, s.y, s.rot, editorLayer, firstChannel() + s.color, s.z + 10,
            s.w / 30.f, s.h / 30.f);
    }
    return out;
}

class $modify(DecorUI, EditorUI) {
public:
    struct Fields {
        std::vector<Ref<GameObject>> preview;
        std::string objects;
        Selection selection;
        decor::Style style = decor::Mix;
        unsigned seed = 1;
        bool fill = true;
        Ref<CCMenu> bar;
    };

    bool init(LevelEditorLayer* lel) {
        if (!EditorUI::init(lel)) return false;

        if (m_copyBtn && m_copyBtn->getParent()) {
            auto menu = m_copyBtn->getParent();
            auto sprite = ButtonSprite::create("Decor", 30, true, "bigFont.fnt", "GJ_button_04.png", 30.f, .6f);
            auto button = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(DecorUI::onDecor));
            button->setID("auto-decor-button"_spr);
            menu->insertBefore(button, m_copyBtn);
            menu->updateLayout();
        }
        return true;
    }

    void onDecor(CCObject*);

    void removePreview() {
        auto f = m_fields.self();
        for (auto const& obj : f->preview) {
            if (m_editorLayer->m_objects->containsObject(obj))
                m_editorLayer->removeObject(obj, true);
        }
        f->preview.clear();
    }

    void showPreview() {
        auto f = m_fields.self();
        removePreview();
        auto shapes = decor::generate(f->selection.boxes, f->selection.spikes, f->style, f->seed, f->fill);
        f->objects = toObjectString(shapes, f->selection.editorLayer);
        Notification::create(fmt::format("{} objects", shapes.size()),
            shapes.size() > 4000 ? NotificationIcon::Warning : NotificationIcon::Info)->show();
        setupColors(m_editorLayer);
        if (auto created = this->pasteObjects(f->objects, true, true)) {
            for (auto obj : CCArrayExt<GameObject*>(created)) f->preview.push_back(obj);
            m_editorLayer->updateObjectColors(created);
        }
        this->deselectAll();
        showBar();
    }

    void showBar() {
        auto f = m_fields.self();
        if (f->bar) return;
        auto size = CCDirector::get()->getWinSize();
        auto menu = CCMenu::create();
        menu->setPosition({size.width / 2, size.height - 60.f});

        auto add = [&](char const* text, char const* bg, SEL_MenuHandler handler, float x) {
            auto sprite = ButtonSprite::create(text, "goldFont.fnt", bg, .8f);
            sprite->setScale(.7f);
            auto button = CCMenuItemSpriteExtra::create(sprite, this, handler);
            button->setPosition({x, 0.f});
            menu->addChild(button);
        };
        add("Build", "GJ_button_01.png", menu_selector(DecorUI::onBuild), -90.f);
        add("Other", "GJ_button_02.png", menu_selector(DecorUI::onOther), 0.f);
        add("Cancel", "GJ_button_06.png", menu_selector(DecorUI::onCancel), 90.f);

        this->addChild(menu, 100);
        f->bar = menu;
    }

    void closeBar() {
        auto f = m_fields.self();
        if (f->bar) f->bar->removeFromParent();
        f->bar = nullptr;
    }

    void cancelPreview() {
        removePreview();
        closeBar();
    }

    void onOther(CCObject*) {
        m_fields->seed++;
        showPreview();
    }

    void onCancel(CCObject*) {
        cancelPreview();
    }

    void onBuild(CCObject*) {
        removePreview();
        closeBar();
        // noUndo = false: вся постройка отменяется одним Undo
        if (auto created = this->pasteObjects(m_fields->objects, true, false)) {
            m_editorLayer->updateObjectColors(created);
        }
        this->updateButtons();
        Notification::create("Decor built", NotificationIcon::Success)->show();
    }
};

class DecorPopup : public Popup {
protected:
    DecorUI* m_ui = nullptr;
    bool m_fill = true;

    bool init(DecorUI* ui) {
        if (!Popup::init(260.f, 262.f)) return false;
        m_ui = ui;
        this->setTitle("Auto Decor");

        char const* names[] = {"Neon Pink", "Neon Blue", "Ice", "Frozen Rock", "Pink + Blue"};
        char const* textures[] = {"GJ_button_03.png", "GJ_button_02.png", "GJ_button_01.png", "GJ_button_05.png", "GJ_button_04.png"};
        auto size = m_mainLayer->getContentSize();

        for (int i = 0; i < 5; i++) {
            auto sprite = ButtonSprite::create(names[i], 140, true, "bigFont.fnt", textures[i], 30.f, .7f);
            auto button = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(DecorPopup::onStyle));
            button->setTag(i);
            m_buttonMenu->addChildAtPosition(button, Anchor::Center, {0.f, 70.f - i * 34.f});
        }

        auto toggle = CCMenuItemToggler::createWithStandardSprites(this, menu_selector(DecorPopup::onFill), .6f);
        toggle->toggle(true);
        m_buttonMenu->addChildAtPosition(toggle, Anchor::Bottom, {-30.f, 24.f});

        auto label = CCLabelBMFont::create("Fill", "bigFont.fnt");
        label->setScale(.45f);
        m_mainLayer->addChildAtPosition(label, Anchor::Bottom, {10.f, 24.f});
        return true;
    }

    void onFill(CCObject*) {
        m_fill = !m_fill;
    }

    void onStyle(CCObject* sender) {
        auto f = m_ui->m_fields.self();
        f->style = static_cast<decor::Style>(sender->getTag());
        f->fill = m_fill;
        auto ui = m_ui;
        this->onClose(nullptr);
        ui->showPreview();
    }

public:
    static DecorPopup* create(DecorUI* ui) {
        auto ret = new DecorPopup;
        if (ret->init(ui)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

void DecorUI::onDecor(CCObject*) {
    auto f = m_fields.self();
    cancelPreview();
    f->selection = readSelection(this);
    if (f->selection.boxes.empty() && f->selection.spikes.empty()) {
        FLAlertLayer::create("Auto Decor", "Select some <cy>blocks</c> first.", "OK")->show();
        return;
    }
    if (f->selection.boxes.size() > 300) {
        FLAlertLayer::create("Auto Decor", "Select <cy>300 blocks</c> or less.", "OK")->show();
        return;
    }
    DecorPopup::create(this)->show();
}

// Предпросмотр не должен попасть в сохранение уровня
class $modify(EditorPauseLayer) {
    bool init(LevelEditorLayer* lel) {
        if (lel->m_editorUI) static_cast<DecorUI*>(lel->m_editorUI)->cancelPreview();
        return EditorPauseLayer::init(lel);
    }
};
