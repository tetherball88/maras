import { useModalStore } from '@/store/useModalStore'

type TranslateFn = (key: string, params?: Record<string, string | number>) => string

export function confirmUnblockChildProtection(opts: {
  childId: string
  childName: string
  reason?: string | null
  isPermanent?: boolean
  t: TranslateFn
  onConfirm: () => void
}): void {
  const { childId, childName, reason, isPermanent, t, onConfirm } = opts
  const detailReason = reason || t('settings.children.unblockModalReasonFallback')
  const message = isPermanent
    ? t('settings.children.unblockPermanentModalMessage', {
        name: childName,
        reason: detailReason,
      })
    : t('settings.children.unblockModalMessage', {
        name: childName,
        reason: detailReason,
      })

  useModalStore.getState().showModal(
    {
      modalId: `child_unblock_${childId}_${Date.now()}`,
      title: t('settings.children.unblockModalTitle', { name: childName }),
      message,
      tone: isPermanent ? 'danger' : 'warning',
      buttons: [
        {
          id: 'confirm',
          label: t('settings.children.unblockModalConfirm'),
          variant: isPermanent ? 'danger' : 'default',
        },
        {
          id: 'cancel',
          label: t('settings.children.unblockModalCancel'),
          variant: 'secondary',
        },
      ],
    },
    (buttonId) => {
      if (buttonId === 'confirm') {
        onConfirm()
      }
    },
  )
}

export function confirmIgnoreModQuestProtection(opts: {
  questKey: string
  questLabel: string
  t: TranslateFn
  onConfirm: () => void
}): void {
  const { questKey, questLabel, t, onConfirm } = opts
  useModalStore.getState().showModal(
    {
      modalId: `quest_ignore_${questKey}_${Date.now()}`,
      title: t('settings.children.ignoreQuestModalTitle'),
      message: t('settings.children.ignoreQuestModalMessage', {
        quest: questLabel || questKey,
      }),
      tone: 'warning',
      buttons: [
        {
          id: 'confirm',
          label: t('settings.children.ignoreQuestModalConfirm'),
          variant: 'default',
        },
        {
          id: 'cancel',
          label: t('settings.children.unblockModalCancel'),
          variant: 'secondary',
        },
      ],
    },
    (buttonId) => {
      if (buttonId === 'confirm') {
        onConfirm()
      }
    },
  )
}
