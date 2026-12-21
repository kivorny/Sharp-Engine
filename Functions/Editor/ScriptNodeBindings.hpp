#pragma once

// Controle hierarquico de nodes pelo ShScripts.
//
// Regra (pedido do Theo): o script controla o node onde ele esta
// conectado e TODOS os descendentes dele - filhos, filhos dos
// filhos e assim por diante. Um script no Scene3D/Cena3D controla
// todos os nodes abaixo dele. Nao existe acesso para cima (pai):
// cada script manda so na sua subarvore.
//
// Sintaxe dentro do .shscripts:
//   eu.definirPosicao(0, 2, 0)              // o proprio node
//   var braco = filho("Braco")              // filho direto
//   var mao = descendente("Braco/Mao")      // caminho de filhos
//   var pe = descendente("Pe")              // busca recursiva
//   mao.definirPosicao(1, 0, 0)
//   mao.mover(0, 0.5, 0)
//   print(mao.posicao()[1])
//   mao.esconder(); mao.mostrar()
//   var todos = descendentes();             // todos abaixo
//   for (var i = 0; i < len(todos); i = i + 1) { todos[i].mostrar(); }
//   fun atualizar(delta) { ... }            // roda todo frame
//
// Aliases em ingles: child/descendant/children/descendants,
// name/type/position/setPosition/move/rotation/setRotation/
// rotate/scale/setScale/visible/setVisible/show/hide, update.

#include "EditorProject.hpp"
#include "Engine/Scripting/ShScripts/Runtime/ShRuntime.hpp"
#include "Engine/Scripting/ShScripts/Runtime/ScriptInstance.hpp"

#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace Sharp::Functions {

namespace ScriptNodeDetail {

using Scripting::Value;

inline std::shared_ptr<SceneNode> LockNode(
    const std::weak_ptr<SceneNode>& weak) {
    auto node = weak.lock();
    if (!node) throw std::runtime_error("esse node nao existe mais");
    return node;
}

inline double NumberArg(const std::vector<Value>& args, size_t i,
                        const char* fn) {
    if (i >= args.size() || !args[i].IsNumber())
        throw std::invalid_argument(std::string(fn) +
                                    " espera numeros como argumentos");
    return args[i].AsNumber();
}

inline std::string StringArg(const std::vector<Value>& args, size_t i,
                             const char* fn) {
    if (i >= args.size() || !args[i].IsString())
        throw std::invalid_argument(std::string(fn) +
                                    " espera o nome do node (texto)");
    return args[i].AsString();
}

inline Value Native(std::string name, int arity,
                    std::function<Value(const std::vector<Value>&)> call) {
    auto fn = std::make_shared<Scripting::NativeFunction>();
    fn->Name = std::move(name);
    fn->Arity = arity;
    fn->Call = std::move(call);
    return Value(std::move(fn));
}

inline Value Vec3Value(const float v[3]) {
    auto array = std::make_shared<Scripting::ScriptArray>();
    array->Elements = {Value(static_cast<double>(v[0])),
                       Value(static_cast<double>(v[1])),
                       Value(static_cast<double>(v[2]))};
    return Value(std::move(array));
}

// Filho direto pelo nome (sem descer na arvore).
inline std::shared_ptr<SceneNode> FindChild(
    const std::shared_ptr<SceneNode>& node, const std::string& name) {
    if (!node) return nullptr;
    for (const auto& child : node->children)
        if (child && child->name == name) return child;
    return nullptr;
}

// Descendente: "A/B/C" anda filho a filho; nome simples busca
// recursivamente em toda a subarvore (filhos, netos, bisnetos...).
inline std::shared_ptr<SceneNode> FindDescendant(
    const std::shared_ptr<SceneNode>& node, const std::string& path) {
    if (!node || path.empty()) return nullptr;
    if (path.find('/') != std::string::npos) {
        auto current = node;
        size_t start = 0;
        while (start <= path.size()) {
            const size_t slash = path.find('/', start);
            const std::string part = path.substr(
                start, slash == std::string::npos ? slash : slash - start);
            if (!part.empty() && part != ".") {
                current = FindChild(current, part);
                if (!current) return nullptr;
            }
            if (slash == std::string::npos) break;
            start = slash + 1;
        }
        return current == node ? nullptr : current;
    }
    if (node->name == path) return node;
    for (const auto& child : node->children) {
        if (!child) continue;
        if (auto found = FindDescendant(child, path)) return found;
    }
    return nullptr;
}

inline void CollectDescendants(
    const std::shared_ptr<SceneNode>& node,
    std::vector<std::shared_ptr<SceneNode>>& out) {
    if (!node) return;
    for (const auto& child : node->children) {
        if (!child) continue;
        out.push_back(child);
        CollectDescendants(child, out);
    }
}

inline Value MakeNodeHandle(const std::shared_ptr<SceneNode>& node);

inline Value HandleArray(
    const std::vector<std::shared_ptr<SceneNode>>& nodes) {
    auto array = std::make_shared<Scripting::ScriptArray>();
    for (const auto& node : nodes)
        array->Elements.push_back(MakeNodeHandle(node));
    return Value(std::move(array));
}

// Um node visto pelo script: objeto com metodos que leem/escrevem
// direto no SceneNode real (posicao, rotacao, escala, visivel...).
inline Value MakeNodeHandle(const std::shared_ptr<SceneNode>& node) {
    auto inst = std::make_shared<Scripting::ScriptInstance>("Node");
    std::weak_ptr<SceneNode> weak = node;
    auto set = [&](const char* name, Value value) {
        inst->Set(name, std::move(value));
    };
    auto method = [&](const char* name, int arity, auto call) {
        set(name, Native(name, arity, call));
    };
    auto vec3 = [&](const char* name, float (SceneNode::*member)[3]) {
        method(name, 0, [weak, member](const std::vector<Value>&) {
            return Vec3Value((LockNode(weak).get()->*member));
        });
    };
    auto setVec3 = [&](const char* name, float (SceneNode::*member)[3],
                       bool add) {
        method(name, 3, [weak, member, add, name](
                            const std::vector<Value>& args) {
            auto target = LockNode(weak);
            for (int i = 0; i < 3; ++i) {
                const float v = static_cast<float>(NumberArg(args, i, name));
                (target.get()->*member)[i] =
                    add ? (target.get()->*member)[i] + v : v;
            }
            return Value();
        });
    };

    method("nome", 0, [weak](const std::vector<Value>&) {
        return Value(LockNode(weak)->name);
    });
    method("tipo", 0, [weak](const std::vector<Value>&) {
        return Value(LockNode(weak)->type);
    });
    vec3("posicao", &SceneNode::position);
    setVec3("definirPosicao", &SceneNode::position, false);
    setVec3("mover", &SceneNode::position, true);
    vec3("rotacao", &SceneNode::rotation);
    setVec3("definirRotacao", &SceneNode::rotation, false);
    setVec3("girar", &SceneNode::rotation, true);
    vec3("escala", &SceneNode::scale);
    setVec3("definirEscala", &SceneNode::scale, false);
    method("visivel", 0, [weak](const std::vector<Value>&) {
        return Value(LockNode(weak)->visible);
    });
    method("definirVisivel", 1, [weak](const std::vector<Value>& args) {
        LockNode(weak)->visible = args[0].Truthy();
        return Value();
    });
    method("mostrar", 0, [weak](const std::vector<Value>&) {
        LockNode(weak)->visible = true;
        return Value();
    });
    method("esconder", 0, [weak](const std::vector<Value>&) {
        LockNode(weak)->visible = false;
        return Value();
    });
    method("cor", 0, [weak](const std::vector<Value>&) {
        auto target = LockNode(weak);
        auto array = std::make_shared<Scripting::ScriptArray>();
        for (int i = 0; i < 4; ++i)
            array->Elements.push_back(
                Value(static_cast<double>(target->color[i])));
        return Value(std::move(array));
    });
    method("definirCor", -1, [weak](const std::vector<Value>& args) {
        if (args.size() < 3 || args.size() > 4)
            throw std::invalid_argument(
                "definirCor espera r, g, b e alfa opcional");
        auto target = LockNode(weak);
        for (size_t i = 0; i < args.size(); ++i)
            target->color[i] =
                static_cast<float>(NumberArg(args, i, "definirCor"));
        return Value();
    });
    // Navegacao sempre para baixo: filhos e descendentes deste node.
    method("filho", 1, [weak](const std::vector<Value>& args) {
        auto found = FindChild(LockNode(weak), StringArg(args, 0, "filho"));
        if (!found)
            throw std::runtime_error("filho nao encontrado: '" +
                                     args[0].AsString() + "'");
        return MakeNodeHandle(found);
    });
    method("descendente", 1, [weak](const std::vector<Value>& args) {
        auto found =
            FindDescendant(LockNode(weak), StringArg(args, 0, "descendente"));
        if (!found)
            throw std::runtime_error("descendente nao encontrado: '" +
                                     args[0].AsString() + "'");
        return MakeNodeHandle(found);
    });
    method("filhos", 0, [weak](const std::vector<Value>&) {
        return HandleArray(LockNode(weak)->children);
    });
    method("descendentes", 0, [weak](const std::vector<Value>&) {
        std::vector<std::shared_ptr<SceneNode>> all;
        CollectDescendants(LockNode(weak), all);
        return HandleArray(all);
    });

    // Aliases em ingles apontando para os mesmos metodos.
    const std::pair<const char*, const char*> aliases[] = {
        {"name", "nome"},       {"type", "tipo"},
        {"position", "posicao"}, {"setPosition", "definirPosicao"},
        {"move", "mover"},      {"rotation", "rotacao"},
        {"setRotation", "definirRotacao"}, {"rotate", "girar"},
        {"scale", "escala"},    {"setScale", "definirEscala"},
        {"visible", "visivel"}, {"setVisible", "definirVisivel"},
        {"show", "mostrar"},    {"hide", "esconder"},
        {"color", "cor"},       {"setColor", "definirCor"},
        {"child", "filho"},     {"descendant", "descendente"},
        {"children", "filhos"}, {"descendants", "descendentes"},
    };
    for (const auto& [alias, original] : aliases)
        if (const Value* field = inst->Get(original)) set(alias, *field);

    return Value(std::move(inst));
}

} // namespace ScriptNodeDetail

// Instala no runtime o acesso hierarquico a partir do node dono do
// script: `eu` e os atalhos filho/descendente/filhos/descendentes
// (os mesmos metodos de `eu`, sem precisar escrever eu. na frente).
inline void InstallNodeScriptBindings(Scripting::ShRuntime& runtime,
                                      const std::shared_ptr<SceneNode>& owner) {
    using namespace ScriptNodeDetail;
    Value eu = MakeNodeHandle(owner);
    auto inst = eu.AsInstance();
    // DefineNative so cria funcoes; `eu` e um objeto, entao entra
    // como global via um truque simples: funcao que o devolve nao
    // serve (eu.posicao() tem que funcionar direto). Por isso o
    // runtime expoe SetGlobal.
    runtime.SetGlobal("eu", eu);
    runtime.SetGlobal("node", eu);
    for (const char* name :
         {"filho", "descendente", "filhos", "descendentes", "child",
          "descendant", "children", "descendants"}) {
        if (const Value* field = inst->Get(name))
            runtime.SetGlobal(name, *field);
    }
    runtime.DefineNative("buscar", 1,
                         [owner](const std::vector<Value>& args) {
                             auto found = FindDescendant(
                                 owner, StringArg(args, 0, "buscar"));
                             if (!found)
                                 throw std::runtime_error(
                                     "descendente nao encontrado: '" +
                                     args[0].AsString() + "'");
                             return MakeNodeHandle(found);
                         });
}

// Nodes com script na arvore, em ordem (pai antes dos filhos): o
// script do Scene3D roda antes dos scripts abaixo dele.
inline void CollectScriptNodes(
    const std::shared_ptr<SceneNode>& node,
    std::vector<std::shared_ptr<SceneNode>>& out) {
    if (!node) return;
    if (!node->scriptPath.empty()) out.push_back(node);
    for (const auto& child : node->children) CollectScriptNodes(child, out);
}

// Foto das transformacoes antes do Play, para o script nao sujar
// a cena do editor: ao parar, tudo volta como estava.
struct NodeTransformSnapshot {
    std::weak_ptr<SceneNode> node;
    float position[3];
    float rotation[3];
    float scale[3];
    float color[4];
    bool visible;
};

inline void SnapshotTransforms(const std::shared_ptr<SceneNode>& node,
                               std::vector<NodeTransformSnapshot>& out) {
    if (!node) return;
    NodeTransformSnapshot snap;
    snap.node = node;
    for (int i = 0; i < 3; ++i) {
        snap.position[i] = node->position[i];
        snap.rotation[i] = node->rotation[i];
        snap.scale[i] = node->scale[i];
    }
    for (int i = 0; i < 4; ++i) snap.color[i] = node->color[i];
    snap.visible = node->visible;
    out.push_back(snap);
    for (const auto& child : node->children) SnapshotTransforms(child, out);
}

inline void RestoreTransforms(
    const std::vector<NodeTransformSnapshot>& snapshot) {
    for (const auto& snap : snapshot) {
        auto node = snap.node.lock();
        if (!node) continue;
        for (int i = 0; i < 3; ++i) {
            node->position[i] = snap.position[i];
            node->rotation[i] = snap.rotation[i];
            node->scale[i] = snap.scale[i];
        }
        for (int i = 0; i < 4; ++i) node->color[i] = snap.color[i];
        node->visible = snap.visible;
    }
}

} // namespace Sharp::Functions
