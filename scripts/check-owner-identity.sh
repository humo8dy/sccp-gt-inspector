#!/usr/bin/env bash
set -euo pipefail

expected_email='40736864+humo8dy@users.noreply.github.com'
invalid=0

while IFS=$'\t' read -r commit_sha author_email committer_email; do
  for identity_email in "$author_email" "$committer_email"; do
    if [[ "$identity_email" =~ ^([0-9]+\+)?humo8dy@users\.noreply\.github\.com$ ]] &&
       [[ "$identity_email" != "$expected_email" ]]; then
      printf 'Invalid repository-owner GitHub noreply identity in %s: %s\n' \
        "$commit_sha" "$identity_email" >&2
      invalid=1
    fi
  done
done < <(git log --format='%H%x09%ae%x09%ce' HEAD)

if (( invalid )); then
  echo "Use 40736864+humo8dy@users.noreply.github.com for commits authored or committed as humo8dy." >&2
  exit 1
fi

echo "Repository-owner GitHub noreply identity is valid."
