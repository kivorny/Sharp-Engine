#pragma once

#include "../Diagnostics/SourceLocation.hpp"
#include <memory>

namespace Sharp::Scripting {

class AstVisitor;

class AstNode {
public:
    explicit AstNode(SourceLocation loc) : m_location(std::move(loc)) {}
    virtual ~AstNode() = default;

    virtual void Accept(AstVisitor& visitor) = 0;

    const SourceLocation& Location() const noexcept { return m_location; }

protected:
    SourceLocation m_location;
};

using AstNodePtr = std::unique_ptr<AstNode>;

} // namespace Sharp::Scripting
