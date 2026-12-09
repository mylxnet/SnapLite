#include "annotate/AnnotationStack.h"

#include <utility>

namespace snaplite::annotate {

bool AnnotationStack::Push(Annotation a)
{
    if (!IsMeaningful(a))
        return false;
    items_.push_back(std::move(a));
    return true;
}

bool AnnotationStack::Undo()
{
    if (items_.empty())
        return false;
    items_.pop_back();
    return true;
}

bool AnnotationStack::Empty() const
{
    return items_.empty();
}

size_t AnnotationStack::Size() const
{
    return items_.size();
}

const std::vector<Annotation>& AnnotationStack::Items() const
{
    return items_;
}

void AnnotationStack::Clear()
{
    items_.clear();
}

} // namespace snaplite::annotate
