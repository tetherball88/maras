import React from 'react'
import {
  Baby,
  Flame,
  GraduationCap,
  Heart,
  HeartCrack,
  Home,
  Lock,
  Shield,
  Skull,
  Sparkles,
  Unlock,
} from 'lucide-react'
import { StatusIcon } from '../shared/StatusBadge'
import { areSameFormId } from '../../utils/statusAvailability'
import { ChronicleActorRef, ChronicleEvent } from './chronicleEvents'

const TOKEN_SPLIT_RE = /(\{[A-Za-z0-9_.-]+\})/g

type TranslateFn = (
  key: string,
  vars?: Record<string, string | number | boolean | undefined | null>,
) => string

export interface SentenceTemplateSource {
  id: string
  templateKey?: string
  actorTokens?: Record<string, ChronicleActorRef>
  textTokens?: Record<string, string>
}

export const ChronicleSentence: React.FC<{
  ev: SentenceTemplateSource
  t: TranslateFn
  openNpcDetail: (npcId: string) => void
  selfNpcId?: string
  className?: string
}> = ({
  ev,
  t,
  openNpcDetail,
  selfNpcId,
  className = 'text-sm text-foreground-secondary leading-snug',
}) => {
  if (!ev.templateKey) return null
  const rawTemplate = t(ev.templateKey)
  const parts = rawTemplate.split(TOKEN_SPLIT_RE)

  const renderActorLink = (actorId: string | undefined, name: string, key: string) => {
    if (!actorId || (selfNpcId && areSameFormId(actorId, selfNpcId))) {
      return (
        <span key={key} className="font-bold text-foreground-primary">
          {name}
        </span>
      )
    }
    return (
      <span
        key={key}
        role="button"
        tabIndex={0}
        onClick={(e) => {
          e.stopPropagation()
          openNpcDetail(actorId)
        }}
        onKeyDown={(e) => {
          if (e.key === 'Enter' || e.key === ' ') {
            e.preventDefault()
            openNpcDetail(actorId)
          }
        }}
        className="font-bold text-foreground-primary hover:text-accent-bright hover:underline cursor-pointer transition-colors"
      >
        {name}
      </span>
    )
  }

  return (
    <div className={className}>
      {parts.map((part, idx) => {
        if (part.startsWith('{') && part.endsWith('}')) {
          const token = part.slice(1, -1)
          const actorRef = ev.actorTokens?.[token]
          if (actorRef) {
            return renderActorLink(actorRef.id, actorRef.name, `${ev.id}-tok-${idx}`)
          }
          const textVal = ev.textTokens?.[token]
          if (textVal !== undefined) {
            return (
              <span key={`${ev.id}-tok-${idx}`} className="font-semibold text-accent-bright">
                {textVal}
              </span>
            )
          }
        }
        return <React.Fragment key={`${ev.id}-txt-${idx}`}>{part}</React.Fragment>
      })}
    </div>
  )
}

export const ChronicleMedallion: React.FC<{
  ev: ChronicleEvent
  compact?: boolean
}> = ({ ev, compact = false }) => {
  const sizeClass = compact ? 'w-[1.5rem] h-[1.5rem]' : 'w-[2.125rem] h-[2.125rem]'
  const iconClass = compact ? 'w-[0.75rem] h-[0.75rem]' : 'w-[1rem] h-[1rem]'
  const baseClass = compact ? `medallion ${sizeClass}` : `medallion medallion-glow ${sizeClass}`

  if (ev.kind === 'status' && ev.status !== undefined) {
    return <StatusIcon status={ev.status} size={compact ? '1.5rem' : '2.125rem'} glow={!compact} />
  }
  if (ev.kind === 'training') {
    return (
      <span className={`${baseClass} border-status-rose/50`}>
        <GraduationCap className={`${iconClass} text-status-rose`} />
      </span>
    )
  }
  if (ev.kind === 'graduation') {
    return (
      <span className={`${baseClass} border-border-accent`}>
        <GraduationCap className={`${iconClass} text-accent-bright`} />
      </span>
    )
  }
  if (ev.kind === 'growth') {
    return (
      <span className={`${baseClass} border-border-accent`}>
        <Sparkles className={`${iconClass} text-accent-bright`} />
      </span>
    )
  }
  if (ev.kind === 'expecting') {
    return (
      <span className={`${baseClass} border-status-rose/50`}>
        <Heart className={`${iconClass} text-status-rose`} />
      </span>
    )
  }
  if (ev.kind === 'birth' || ev.kind === 'adoption') {
    return (
      <span className={`${baseClass} border-border-accent`}>
        <Baby className={`${iconClass} text-accent-bright`} />
      </span>
    )
  }
  if (ev.kind === 'custody') {
    return (
      <span className={`${baseClass} border-border-accent`}>
        <Shield className={`${iconClass} text-accent`} />
      </span>
    )
  }
  if (ev.kind === 'move') {
    return (
      <span className={`${baseClass} border-status-success/45`}>
        <Home className={`${iconClass} text-status-success`} />
      </span>
    )
  }
  if (ev.kind === 'open_rel') {
    const isOpened = ev.code === 'relationship_opened' || ev.code === 'open_rel_opened'
    return (
      <span className={`${baseClass} ${isOpened ? 'border-status-rose/50' : 'border-border-accent'}`}>
        {isOpened ? (
          <Unlock className={`${iconClass} text-status-rose`} />
        ) : (
          <Lock className={`${iconClass} text-accent`} />
        )}
      </span>
    )
  }
  if (ev.kind === 'death') {
    return (
      <span className={`${baseClass} border-status-danger/55`}>
        <Skull className={`${iconClass} text-status-danger`} />
      </span>
    )
  }
  if (ev.kind === 'pregnancy_lost') {
    return (
      <span className={`${baseClass} border-status-danger/55`}>
        <HeartCrack className={`${iconClass} text-status-danger`} />
      </span>
    )
  }
  return (
    <span className={`${baseClass} border-status-danger/55`}>
      <Flame className={`${iconClass} text-status-danger`} />
    </span>
  )
}
