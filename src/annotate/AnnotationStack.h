#pragma once

#include <vector>

#include "annotate/Annotation.h"

namespace snaplite::annotate {

// 标注列表 + 撤销栈；Empty() 由上层用来决定选区是否锁定
class AnnotationStack {
public:
    bool Push(Annotation a);              // IsMeaningful 为 false 时不入栈，返回 false
    bool Undo();                          // 弹出最后一个；空栈返回 false
    bool Empty() const; size_t Size() const;
    const std::vector<Annotation>& Items() const;
    void Clear();

private:
    std::vector<Annotation> items_;
};

} // namespace snaplite::annotate
