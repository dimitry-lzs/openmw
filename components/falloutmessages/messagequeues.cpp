#include "messagequeues.hpp"

#include <algorithm>

namespace FalloutMessages
{
    bool NotificationQueue::push(Notification notification, bool moveToHead)
    {
        if (notification.mText.empty())
            return false;
        if (!mQueue.empty() && !moveToHead && mQueue.back().mText == notification.mText)
            return false;
        if (moveToHead && !mQueue.empty())
        {
            // The one showing is done; the new one takes its place now.
            mQueue.pop_front();
            mQueue.push_front(std::move(notification));
            mShownFor = 0.f;
            mChanged = true;
            return true;
        }
        const bool wasEmpty = mQueue.empty();
        mQueue.push_back(std::move(notification));
        if (wasEmpty)
        {
            mShownFor = 0.f;
            mChanged = true;
        }
        return true;
    }

    void NotificationQueue::update(float seconds)
    {
        if (mQueue.empty())
            return;
        mShownFor += seconds;
        if (mShownFor < mQueue.front().mSeconds)
            return;
        // The next one's time starts when it appears, not when the last one
        // should have gone: the original stamps the time it puts one up.
        mQueue.pop_front();
        mShownFor = 0.f;
        mChanged = true;
    }

    bool NotificationQueue::takeChanged()
    {
        const bool changed = mChanged;
        mChanged = false;
        return changed;
    }

    void NotificationQueue::clear()
    {
        mChanged = !mQueue.empty();
        mQueue.clear();
        mShownFor = 0.f;
    }

    void MessageBoxQueue::push(MessageBoxRequest request)
    {
        mPressed.erase(request.mRequester);
        mQueue.push_back(std::move(request));
    }

    bool MessageBoxQueue::answer(std::size_t index)
    {
        if (mQueue.empty())
            return false;
        const MessageBoxRequest& front = mQueue.front();
        const bool shown = std::any_of(front.mButtons.begin(), front.mButtons.end(),
            [&](const ShownButton& button) { return button.mIndex == index; });
        if (!shown)
            return false;
        mPressed[front.mRequester] = static_cast<int>(index);
        mQueue.pop_front();
        return true;
    }

    void MessageBoxQueue::dropFront()
    {
        if (!mQueue.empty())
            mQueue.pop_front();
    }

    int MessageBoxQueue::takeButtonPressed(const ESM::RefId& requester)
    {
        const auto found = mPressed.find(requester);
        if (found == mPressed.end())
            return -1;
        const int index = found->second;
        mPressed.erase(found);
        return index;
    }

    int MessageBoxQueue::peekButtonPressed(const ESM::RefId& requester) const
    {
        const auto found = mPressed.find(requester);
        return found == mPressed.end() ? -1 : found->second;
    }

    void MessageBoxQueue::clear()
    {
        mQueue.clear();
        mPressed.clear();
    }
}
