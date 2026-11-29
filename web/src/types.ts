export type Visibility = 'public' | 'private';
export type SortField = 'title' | 'author' | 'uploadedAt';

export interface User {
  id: number;
  email: string;
  name: string;
  quotaBytes: number;
  usedBytes: number;
}

export interface Video {
  id: string;
  ownerId: number;
  author: string;
  title: string;
  topic: string;
  tags: string[];
  durationSeconds: number;
  uploadedAt: number;
  sizeBytes: number;
  visibility: Visibility;
  status: 'processing' | 'ready' | 'failed';
}

export interface VideoPage {
  items: Video[];
  total: number;
  page: number;
  pageSize: number;
}

export interface VideoDraft {
  title: string;
  topic: string;
  tags: string[];
  visibility: Visibility;
}
